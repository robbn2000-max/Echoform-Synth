#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace ef;

EchoformProcessor::EchoformProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Input", juce::AudioChannelSet::stereo(), false)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "ECHOFORM", createLayout())
{
    for (auto& d : paramDefs())
        raw[d.id] = apvts.getRawParameterValue (d.id);
    formatManager.registerBasicFormats();
    initBuiltinWavetables();
    startTimerHz (4);
}

EchoformProcessor::~EchoformProcessor() { matcher.cancel(); stopTimer(); }

bool EchoformProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    for (int i = 0; i < layouts.inputBuses.size(); ++i)
    {
        const auto in = layouts.getChannelSet (true, i);
        if (! in.isDisabled() && in != juce::AudioChannelSet::stereo() && in != juce::AudioChannelSet::mono()) return false;
    }
    return true;
}

ValueGetter EchoformProcessor::getter() const
{
    return [this] (const char* id)
    {
        auto it = raw.find (id);
        return it != raw.end() && it->second != nullptr ? it->second->load() : 0.0f;
    };
}

void EchoformProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    auto g = getter();
    synth.setParams (makeSynthParams (g));
    sampler.setParams (makeSamplerParams (g));
    synth.prepare (sampleRate);
    sampler.prepare (sampleRate);
    bass.setParams (makeBassParams (g));
    bass.prepare (sampleRate);
    ducker.prepare (sampleRate);
    const int bs = juce::jmax (512, samplesPerBlock);
    synthBuf.setSize (2, bs); smpBuf.setSize (2, bs); bassBuf.setSize (2, bs); scBuf.setSize (2, bs);
    gains.assign ((size_t) bs, 1.0f); triggers.reserve (256);
    for (auto& ch : noteMap) for (auto& n : ch) n = -1;
    fx.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
}

void EchoformProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    auto g = getter();
    const auto scp = makeSidechainParams (g);

    if (synthBuf.getNumSamples() < n)
    {
        // host sent a bigger block than announced: grow (rare)
        synthBuf.setSize (2, n, false, false, true); smpBuf.setSize (2, n, false, false, true);
        bassBuf.setSize (2, n, false, false, true); scBuf.setSize (2, n, false, false, true);
        gains.resize ((size_t) n, 1.0f);
    }

    // ---- sidechain input (read before the buffer is cleared)
    bool haveSc = false;
    if (getBusCount (true) > 1)
    {
        auto* bus = getBus (true, 1);
        if (bus != nullptr && bus->isEnabled())
        {
            auto sc = getBusBuffer (buffer, true, 1);
            if (sc.getNumChannels() > 0)
            {
                for (int c = 0; c < 2; ++c) scBuf.copyFrom (c, 0, sc, juce::jmin (c, sc.getNumChannels() - 1), 0, n);
                haveSc = true;
            }
        }
    }
    buffer.clear();
    auto out = getBusBuffer (buffer, false, 0);
    if (out.getNumChannels() == 0) return;

    // pick up newly loaded samples without blocking
    {
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked())
        {
            if (samplePending) { sampler.setSample (pendingSample); samplePending = false; }
            if (kickPending)   { bass.setKickSample (pendingKick); kickPending = false; }
            if (bassSmpPending) { bass.setBassSample (pendingBassSmp); bassSmpPending = false; }
            if (tablePending)  { audioTable = pendingTable; tablePending = false; }
        }
    }

    lastBlockTime.store (juce::Time::getMillisecondCounter());
    int swap = swapState.load();
    if (swap == swapStart)
    {
        synth.killAll(); sampler.killAll(); bass.killAll(); fx.reset();
        swapState.compare_exchange_strong (swap, swapNone); swap = swapNone;
    }
    keyboardState.processNextMidiBuffer (midi, 0, n, true);

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;
    synth.mod.bpm = bpm;

    {
        auto sp = makeSynthParams (g);
        if (sp.oscATable == customWavetableIndex()) sp.tableA = audioTable.get();
        if (sp.oscBTable == customWavetableIndex()) sp.tableB = audioTable.get();
        synth.setParams (sp);
    }
    sampler.setParams (makeSamplerParams (g));
    { auto bp = makeBassParams (g); bp.bpm = bpm; bass.setParams (bp); }
    const bool scaleOn = g ("scaleOn") > 0.5f;
    const int scaleRoot = (int) g ("scaleRoot"), scaleType = (int) g ("scaleType"), scaleMode = (int) g ("scaleMode");

    for (auto* b : { &synthBuf, &smpBuf, &bassBuf }) b->clear (0, n);
    triggers.clear();

    auto renderTo = [&] (int from, int to)
    {
        if (to <= from) return;
        synth.render (synthBuf, from, to - from);
        sampler.render (smpBuf, from, to - from);
        bass.render (bassBuf, from, to - from);
    };

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        renderTo (pos, t); pos = juce::jmax (pos, t);
        auto msg = meta.getMessage();

        // MIDI trigger notes for the sidechain are consumed here
        if (scp.source == 2 && msg.getChannel() == scp.midiChannel && (msg.isNoteOnOrOff()))
        {
            if (msg.isNoteOn()) triggers.push_back (t);
            continue;
        }
        // scale lock
        if (scaleOn && msg.isNoteOnOrOff())
        {
            const int ch = juce::jlimit (1, 16, msg.getChannel()), note = msg.getNoteNumber();
            if (msg.isNoteOn())
            {
                int mapped = note;
                if (! scaleContains (scaleRoot, scaleType, note))
                    mapped = scaleMode == 1 ? scaleSnap (scaleRoot, scaleType, note) : -1;
                noteMap[ch][note] = mapped;
                if (mapped < 0) continue;
                msg.setNoteNumber (mapped);
            }
            else
            {
                const int mapped = noteMap[ch][note] >= 0 ? noteMap[ch][note] : (scaleContains (scaleRoot, scaleType, note) ? note : -1);
                noteMap[ch][note] = -1;
                if (mapped < 0) continue;
                msg.setNoteNumber (mapped);
            }
        }
        synth.handleMidi (msg);
        sampler.handleMidi (msg);
        bass.handleMidi (msg);
    }
    renderTo (pos, n);

    // ---- sidechain ducking
    const bool duck = (scp.source == 1 && haveSc) || scp.source == 2;
    if (duck)
    {
        if (scp.source == 1) ducker.fromAudio (scBuf.getArrayOfReadPointers(), 2, n, scp, gains.data());
        else ducker.fromTriggers (triggers, n, scp, gains.data());
        auto apply = [&] (juce::AudioBuffer<float>& b)
        {
            for (int c = 0; c < 2; ++c) { auto* d = b.getWritePointer (c); for (int i = 0; i < n; ++i) d[i] *= gains[(size_t) i]; }
        };
        if (scp.target == 0 || scp.target == 1) apply (synthBuf);
        if (scp.target == 0 || scp.target == 2) apply (smpBuf);
        if (scp.target == 0 || scp.target == 3) apply (bassBuf);
        duckDisplay.store (ducker.currentReduction());
    }
    else { ducker.reset(); duckDisplay.store (0.0f); }

    juce::AudioBuffer<float> st (synthBuf.getArrayOfWritePointers(), 2, n);
    st.addFrom (0, 0, smpBuf, 0, 0, n); st.addFrom (1, 0, smpBuf, 1, 0, n);
    st.addFrom (0, 0, bassBuf, 0, 0, n); st.addFrom (1, 0, bassBuf, 1, 0, n);

    // preview (imported reference or sample-finder file)
    if (previewPos.load() >= 0)
    {
        const juce::SpinLock::ScopedTryLockType l (previewLock);
        if (l.isLocked())
        {
            int p = previewPos.load();
            const double step = previewRate / getSampleRate();
            for (int i = 0; i < n && p >= 0; ++i)
            {
                if (p + 1 >= (int) previewBuf.size()) { p = -1; break; }
                const float s = previewBuf[(size_t) p] + (previewBuf[(size_t) p + 1] - previewBuf[(size_t) p]) * (float) previewFrac;
                st.getWritePointer (0)[i] += s * 0.5f; st.getWritePointer (1)[i] += s * 0.5f;
                previewFrac += step;
                const int adv = (int) previewFrac; previewFrac -= adv; p += adv;
            }
            previewPos.store (p);
        }
    }

    fx.process (st, makeFxParams (g), bpm);
    if (swap == swapFadeOut) { st.applyGainRamp (0, n, 1.0f, 0.0f); swapState.compare_exchange_strong (swap, swapMuted); }
    else if (swap == swapMuted) st.clear();

    if (out.getNumChannels() == 1)
    {
        out.copyFrom (0, 0, st, 0, 0, n); out.addFrom (0, 0, st, 1, 0, n); out.applyGain (0.5f);
    }
    else { out.copyFrom (0, 0, st, 0, 0, n); out.copyFrom (1, 0, st, 1, 0, n); }

    outputLevel.store (std::max (outputLevel.load() * 0.8f, out.getMagnitude (0, n)));
    {
        const float* l = st.getReadPointer (0); const float* r = st.getReadPointer (1);
        int w = scopeWrite.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            scopeL[(size_t) w].store (l[i], std::memory_order_relaxed);
            scopeR[(size_t) w].store (r[i], std::memory_order_relaxed);
            w = (w + 1) & (scopeSize - 1);
        }
        scopeWrite.store (w, std::memory_order_relaxed);
        scopeCount.fetch_add (n, std::memory_order_release);
    }
    midi.clear();
}

bool EchoformProcessor::isSidechainConnected() const
{
    auto* b = getBus (true, 1);
    return b != nullptr && b->isEnabled();
}

// =================================================================== programs
int EchoformProcessor::getNumPrograms() { return (int) factoryPresets().size(); }
const juce::String EchoformProcessor::getProgramName (int i)
{
    return juce::isPositiveAndBelow (i, (int) factoryPresets().size()) ? juce::String::fromUTF8 (factoryPresets()[(size_t) i].name) : juce::String();
}

void EchoformProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return;
    currentProgram = index;
    apvts.state.setProperty ("program", index, nullptr);     // so the host shows the right name after reloading a project
    resetSynthToDefaults();
    for (auto& [id, v] : factoryPresets()[(size_t) index].values) setParamValue (id, v);
    // the processor may be gone by the time the message arrives (host deleted the track)
    if (onPresetLoaded) juce::MessageManager::callAsync ([this, alive = std::weak_ptr<int> (lifeToken)] { if (! alive.expired() && onPresetLoaded) onPresetLoaded(); });
}

void EchoformProcessor::resetSynthToDefaults()
{
    for (auto& d : paramDefs())
        if ((isSynthParam (d) && juce::String (d.id) != "synthChan" && juce::String (d.id) != "synthOn" && juce::String (d.id) != "synthLevel")
            || juce::String (d.group) == "fx")
            setParamValue (d.id, d.def);
}

void EchoformProcessor::applyBassPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) bassPresets().size())) return;
    pushUndoSnapshot();
    for (auto& d : paramDefs())
    {
        const juce::String grp (d.group), id (d.id);
        if ((grp == "bass" || grp == "kick") && id != "bassChan" && id != "bassKeyLow" && id != "bassKeyHigh" && id != "bassLevel" && id != "kickLevel")
            setParamValue (id, d.def);
    }
    for (auto& [id, v] : bassPresets()[(size_t) index].values) setParamValue (id, v);
    setParamValue ("bassOn", 1.0f);
}

void EchoformProcessor::setParamValue (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        const auto norm = p->convertTo0to1 (realValue);
        if (juce::approximatelyEqual (p->getValue(), norm)) return;   // no needless automation events
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    }
}

float EchoformProcessor::getParamValue (const juce::String& id) const
{
    auto it = raw.find (id.toStdString());
    return it != raw.end() ? it->second->load() : 0.0f;
}

std::map<juce::String, float> EchoformProcessor::synthValues() const
{
    std::map<juce::String, float> m;
    for (auto& d : paramDefs()) if (isSynthParam (d)) m[d.id] = getParamValue (d.id);
    return m;
}

// =================================================================== mutate / undo
void EchoformProcessor::pushUndoSnapshot()
{
    UndoStep step;
    for (auto& d : paramDefs())
        if (isPatchParam (d)) step.values.push_back (apvts.getParameter (d.id)->getValue());
    step.table = customTable; step.presetId = currentPresetId(); step.presetName = currentPresetName();
    undoStack.push_back (std::move (step));
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
}

bool EchoformProcessor::undo()
{
    if (undoStack.empty()) return false;
    auto step = undoStack.back(); undoStack.pop_back();
    size_t i = 0;
    for (auto& d : paramDefs())
        if (isPatchParam (d))
        {
            auto* p = apvts.getParameter (d.id);
            const float v = step.values[i++];
            if (juce::approximatelyEqual (p->getValue(), v)) continue;
            p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture();
        }
    if (step.table != nullptr && step.table != customTable) useWavetable (step.table);
    setCurrentPreset (step.presetId, step.presetName);
    return true;
}

void EchoformProcessor::mutate (float amount)
{
    pushUndoSnapshot();
    for (auto& d : paramDefs())
    {
        if (! d.searchable) continue;
        auto* p = apvts.getParameter (d.id);
        float v = p->getValue();
        if (d.type == PType::Choice)
        {
            if (random.nextFloat() < amount * 0.25f) v = random.nextFloat();
        }
        else if (random.nextFloat() < 0.35f + 0.5f * amount)
        {
            const float g = (random.nextFloat() + random.nextFloat() + random.nextFloat() - 1.5f) * 0.8f; // ~gaussian
            v = juce::jlimit (0.0f, 1.0f, v + g * amount * 0.5f);
        }
        p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture();
    }
}

void EchoformProcessor::randomize()
{
    pushUndoSnapshot();
    auto r = [this] { return random.nextFloat(); };
    for (auto& d : paramDefs())
    {
        if (! d.searchable) continue;
        juce::String id (d.id);
        float v = r();
        if (id.endsWith ("Env") && id != "fltEnv") v = 0.5f + (r() - 0.5f) * 0.5f;
        if (id.startsWith ("lfo") && id != "lfoRate" && id != "lfoWave") v = r() * r() * r();
        if (id == "oscANoise" || id == "oscBNoise" || id == "fmAmount" || id == "fltDrive") v = r() * r();
        if (id == "ampA") v = r() * r() * 0.8f;
        if (id == "cutoff") v = 0.35f + r() * 0.6f;
        if (id == "reso") v = r() * 0.85f;
        if (id == "ampS") v = r() < 0.5f ? 0.0f : r();
        if (id == "oscBOct") v = 0.33f + r() * 0.5f;
        auto* p = apvts.getParameter (d.id);
        p->beginChangeGesture(); p->setValueNotifyingHost (v); p->endChangeGesture();
    }
}

// =================================================================== presets on disk
juce::File EchoformProcessor::userPresetFolder() { return PresetLibrary::presetFolder(); }

bool EchoformProcessor::isPatchParam (const ParamDef& d)
{
    // MIDI channels and key zones belong to the project, not to a sound
    static const juce::StringArray keep { "synthChan", "bassChan", "bassKeyLow", "bassKeyHigh" };
    const juce::String g (d.group), id (d.id);
    if (keep.contains (id)) return false;
    return isSynthParam (d) || g == "fx" || g == "bass" || g == "kick" || id == "smpOn";
}

void EchoformProcessor::setCurrentPreset (const juce::String& id, const juce::String& name)
{
    apvts.state.setProperty ("presetId", id, nullptr);
    apvts.state.setProperty ("presetName", name, nullptr);
    if (onPresetLoaded) onPresetLoaded();
}

EchoformProcessor::SwapGuard::SwapGuard (EchoformProcessor& o) : p (o)
{
    if (p.swapDepth++ > 0) return;
    // only when something is sounding right now; a stopped host never answers
    if (p.isNonRealtime() || p.outputLevel.load() < 1.0e-4f || juce::Time::getMillisecondCounter() - p.lastBlockTime.load() > 200) return;
    p.swapState.store (swapFadeOut);
    for (int i = 0; i < 30 && p.swapState.load() != swapMuted; ++i) juce::Thread::sleep (2);
}
EchoformProcessor::SwapGuard::~SwapGuard() { if (--p.swapDepth == 0 && p.swapState.load() != swapNone) p.swapState.store (swapStart); }

void EchoformProcessor::useWavetable (Wavetable::Ptr t)
{
    { const juce::SpinLock::ScopedLockType l (sampleLock); pendingTable = t; tablePending = true; }
    customTable = t; tableKeepAlive.addIfNotAlreadyThere (t);
}

void EchoformProcessor::resetPatch()
{
    for (auto& d : paramDefs())
        if (isPatchParam (d)) setParamValue (d.id, d.def);
    // a preset only plays the modules it names; without a word it is a synth sound
    setParamValue ("synthOn", 1.0f); setParamValue ("bassOn", 0.0f); setParamValue ("smpOn", 0.0f);
}

bool EchoformProcessor::loadLibraryPreset (const PresetInfo& preset)
{
    const SwapGuard guard (*this);
    if (! preset.isFactory())
    {
        if (! loadUserPreset (preset.file)) return false;
        setCurrentPreset (preset.id, preset.name);
        return true;
    }
    pushUndoSnapshot();
    std::map<juce::String, float> v;
    for (auto& d : paramDefs()) if (isPatchParam (d)) v[d.id] = d.def;
    v["synthOn"] = 1.0f; v["bassOn"] = 0.0f; v["smpOn"] = 0.0f;
    for (auto& [id, x] : preset.values) v[id] = x;
    for (auto& [id, x] : v) setParamValue (id, x);
    setCurrentPreset (preset.id, preset.name);
    return true;
}

bool EchoformProcessor::saveUserPreset (const juce::File& f, const PresetInfo* meta)
{
    juce::ValueTree t ("ECHOFORM_PRESET");
    t.setProperty ("version", 2, nullptr);
    if (meta != nullptr)
    {
        t.setProperty ("name", meta->name, nullptr);
        t.setProperty ("category", meta->category, nullptr);
        t.setProperty ("genres", meta->genres.joinIntoString ("|"), nullptr);
        t.setProperty ("worlds", meta->worlds.joinIntoString ("|"), nullptr);
        t.setProperty ("classics", meta->classics.joinIntoString ("|"), nullptr);
        if (! meta->tags.isEmpty()) t.setProperty ("tags", meta->tags.joinIntoString (" "), nullptr);
        t.setProperty ("note", meta->note, nullptr);
        t.setProperty ("hold", meta->hold, nullptr);
        if (meta->brightness > 0) t.setProperty ("brightness", meta->brightness, nullptr);
        if (meta->length > 0) t.setProperty ("length", meta->length, nullptr);
    }
    const bool withSampler = getParamValue ("smpOn") > 0.5f && currentSample != nullptr;
    for (auto& d : paramDefs())
        if (isPatchParam (d) || (withSampler && isSamplerParam (d) && juce::String (d.id) != "smpChan"))
        {
            juce::ValueTree p ("P"); p.setProperty ("id", d.id, nullptr); p.setProperty ("v", getParamValue (d.id), nullptr);
            t.appendChild (p, nullptr);
        }
    // a patch that plays the custom wavetable (e.g. a resynthesis from the sound import) carries it along
    const int ci = customWavetableIndex();
    if (customTable != nullptr && ((int) getParamValue ("oscATable") == ci || (int) getParamValue ("oscBTable") == ci))
    {
        auto frames = customTable->rawFrames();
        juce::AudioBuffer<float> b (1, (int) frames.size() * Wavetable::size);
        for (size_t fr = 0; fr < frames.size(); ++fr) b.copyFrom (0, (int) fr * Wavetable::size, frames[fr].data(), Wavetable::size);
        SampleData::Ptr sd = makeSample (b, 44100.0, customTable->name, {});
        writeSampleTree (t, "WAVETABLE", sd.get());
    }
    if (withSampler) writeSampleTree (t, "SAMPLE", currentSample.get());
    if (getParamValue ("bassOn") > 0.5f && getParamValue ("kickSource") > 0.5f) writeSampleTree (t, "KICK", kickSample.get());
    if (auto xml = t.createXml()) return xml->writeTo (f);
    return false;
}

bool EchoformProcessor::loadUserPreset (const juce::File& f)
{
    const SwapGuard guard (*this);
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("ECHOFORM_PRESET")) return false;
    pushUndoSnapshot();
    auto t = juce::ValueTree::fromXml (*xml);
    if (auto w = readSampleTree (t.getChildWithName ("WAVETABLE")))
        useWavetable (Wavetable::fromAudio (w->audio.getReadPointer (0), w->audio.getNumSamples(), 44100.0, w->name));
    if (auto s = readSampleTree (t.getChildWithName ("SAMPLE")))
    {
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingSample = s; samplePending = true; }
        currentSample = s; keepAlive.add (s);
    }
    if (auto k = readSampleTree (t.getChildWithName ("KICK")))
    {
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingKick = k; kickPending = true; }
        kickSample = k; keepAlive.add (k);
    }
    // presets from older versions list only synth and effects: everything else falls back to its default
    resetPatch();
    const bool old = (int) t["version"] < 2;
    for (auto c : t)
        if (c.hasType ("P") && ! (old && c["id"].toString() == "synthOn")) setParamValue (c["id"].toString(), (float) c["v"]);
    setCurrentPreset ({}, t.getProperty ("name", f.getFileNameWithoutExtension()).toString());
    return true;
}

// =================================================================== sampler loading
void EchoformProcessor::loadSamplerBuffer (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path)
{
    auto s = makeSample (audio, sr, name, path);

    // root note detection
    auto mono = prepareMono (s->audio, sr, 2.0);
    if (! mono.empty())
    {
        auto a = analyseSound (mono, sr);
        s->pitched = a.pitched;
        s->detectedRoot = a.pitched ? a.midiNote : 60;
        if (a.pitched) { setParamValue ("smpRoot", (float) a.midiNote); setParamValue ("smpFine", -a.cents); }
    }
    {
        const juce::SpinLock::ScopedLockType l (sampleLock);
        pendingSample = s; samplePending = true;
    }
    currentSample = s;
    keepAlive.add (s);
}

bool EchoformProcessor::loadSamplerFile (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const auto maxLen = (juce::int64) (r->sampleRate * 120.0);
    if (r->lengthInSamples > maxLen) error = T ("Hinweis: nur die ersten 120 s wurden geladen.");
    const int len = (int) std::min (r->lengthInSamples, maxLen);
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    loadSamplerBuffer (buf, r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
    setParamValue ("smpOn", 1.0f);          // a sound put into the sampler on purpose should be heard
    return true;
}

void EchoformProcessor::getSamplerPlayPositions (juce::Array<float>& out) const { sampler.getPlayPositions (out); }

void EchoformProcessor::timerCallback()
{
    for (int i = tableKeepAlive.size(); --i >= 0;)
    {
        auto* o = tableKeepAlive.getObjectPointerUnchecked (i);
        const juce::SpinLock::ScopedLockType l (sampleLock);
        if (o != customTable.get() && o->getReferenceCount() == 1 && (! tablePending || pendingTable.get() != o)) tableKeepAlive.remove (i);
    }
    // release samples that are no longer used by the audio thread
    for (int i = keepAlive.size(); --i >= 0;)
    {
        auto* o = keepAlive.getObjectPointerUnchecked (i);
        if (o != currentSample.get() && o != kickSample.get() && o != bassSample.get() && o->getReferenceCount() == 1)
        {
            const juce::SpinLock::ScopedLockType l (sampleLock);
            if ((! samplePending || pendingSample.get() != o) && (! kickPending || pendingKick.get() != o) && (! bassSmpPending || pendingBassSmp.get() != o))
                keepAlive.remove (i);
        }
    }
}

// =================================================================== reference import
bool EchoformProcessor::importReference (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    size_t trimStart = 0;
    auto full = prepareMono (buf, r->sampleRate, 60.0, &trimStart);
    {
        float pk = 0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            float m = 0; for (int c = 0; c < buf.getNumChannels(); ++c) m += buf.getSample (c, i);
            pk = std::max (pk, std::abs (m / (float) buf.getNumChannels()));
        }
        refPeak = juce::jlimit (0.01f, 4.0f, pk);
    }
    if (full.size() < 1024) { error = T ("Die Datei ist zu kurz oder still."); return false; }
    // loops and melodies: recreate one clean note of the instrument, keep the notes for MIDI
    std::vector<NoteEvent> notes; int chosen = -1;
    std::vector<NoteCut> extras;
    auto mono = full;
    const bool loop = extractNoteFromLoop (mono, r->sampleRate, notes, chosen, &extras);
    if (! loop && mono.size() > (size_t) (r->sampleRate * 6.0)) mono.resize ((size_t) (r->sampleRate * 6.0));
    stopPreview();
    matcher.cancel();
    {
        const juce::SpinLock::ScopedLockType l (previewLock);
        refMono = std::move (mono);
        previewBuf = refMono;
        previewPos.store (-1);
    }
    refIsLoop = loop;
    refLoop = loop ? std::move (full) : std::vector<float>();
    refNotes = loop ? std::move (notes) : std::vector<NoteEvent>();
    refExtras = loop ? std::move (extras) : std::vector<NoteCut>();
    refTempo = tempoFromName (f.getFileNameWithoutExtension());
    {
        // the part that is recreated, in the original channels (listening, stereo analysis)
        const double cutStart = loop && chosen >= 0 ? std::max (0.0, refNotes[(size_t) chosen].start - 0.002) : 0.0;
        const int from = juce::jlimit (0, buf.getNumSamples(), (int) trimStart + (int) (cutStart * r->sampleRate));
        const int len = juce::jlimit (0, buf.getNumSamples() - from, (int) refMono.size());
        refStereo.setSize (2, std::max (1, len));
        refStereo.clear();
        for (int c = 0; c < 2; ++c) refStereo.copyFrom (c, 0, buf, std::min (c, buf.getNumChannels() - 1), from, len);
        measureStereo (refStereo, r->sampleRate, refSide, refHighShare);
    }
    refRate = r->sampleRate; previewRate = r->sampleRate; refName = f.getFileNameWithoutExtension(); refPath = f.getFullPathName();
    refAnalysis = analyseSound (refMono, refRate);
    return true;
}

bool EchoformProcessor::exportReferenceMidi (const juce::File& f) const
{
    if (refNotes.empty()) return false;
    const double bpm = refTempo > 0 ? refTempo : 120.0;
    const int ppq = 480;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / bpm)), 0);
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, refName), 0);
    auto tick = [&] (double secs) { return std::round (secs * bpm / 60.0 * ppq); };
    for (auto& n : refNotes)
    {
        if (n.midi < 0) continue;
        const auto vel = (juce::uint8) juce::jlimit (1, 127, (int) std::round (n.velocity * 127.0f));
        seq.addEvent (juce::MidiMessage::noteOn (1, n.midi, vel), tick (n.start));
        seq.addEvent (juce::MidiMessage::noteOff (1, n.midi), std::max (tick (n.start) + 1, tick (n.end) - 1));
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote (ppq); mf.addTrack (seq);
    f.deleteFile();
    juce::FileOutputStream os (f);
    return os.openedOk() && mf.writeTo (os);
}

void EchoformProcessor::referenceToSampler()
{
    if (refPath.isNotEmpty() && ! refIsLoop)
    {
        juce::String err;
        if (loadSamplerFile (juce::File (refPath), err)) return;
    }
    if (refMono.empty()) return;
    juce::AudioBuffer<float> b (1, (int) refMono.size());
    b.copyFrom (0, 0, refMono.data(), (int) refMono.size());
    loadSamplerBuffer (b, refRate, refName, {});
    setParamValue ("smpOn", 1.0f);
}

void EchoformProcessor::previewReference()
{
    if (refMono.empty()) return;
    {
        const juce::SpinLock::ScopedLockType l (previewLock);
        previewBuf = refMono; previewRate = refRate; previewFrac = 0;
    }
    previewPos.store (0);
}

bool EchoformProcessor::previewFile (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) return false;
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 30.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    std::vector<float> mono ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float v = 0; for (int c = 0; c < buf.getNumChannels(); ++c) v += buf.getSample (c, i);
        mono[(size_t) i] = v / (float) buf.getNumChannels() * 1.4f;
    }
    previewPos.store (-1);
    {
        const juce::SpinLock::ScopedLockType l (previewLock);
        previewBuf = std::move (mono); previewRate = r->sampleRate; previewFrac = 0;
    }
    previewPos.store (0);
    return true;
}

bool EchoformProcessor::loadKickFile (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 4.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    auto s = makeSample (buf, r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
    { const juce::SpinLock::ScopedLockType l (sampleLock); pendingKick = s; kickPending = true; }
    kickSample = s; keepAlive.add (s);
    setParamValue ("kickSource", 1.0f);
    setParamValue ("bassOn", 1.0f);         // the kick layer lives in the Bass-Labor
    return true;
}

bool EchoformProcessor::loadBassSampleFile (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 20.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    auto s = makeSample (buf, r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
    auto mono = prepareMono (s->audio, s->sampleRate, 3.0);
    if (! mono.empty()) { auto a = analyseSound (mono, s->sampleRate); s->pitched = a.pitched; s->detectedRoot = a.pitched ? a.midiNote : 36; }
    { const juce::SpinLock::ScopedLockType l (sampleLock); pendingBassSmp = s; bassSmpPending = true; }
    bassSample = s; keepAlive.add (s);
    setParamValue ("bsmpRoot", (float) s->detectedRoot);
    setParamValue ("bsmpOn", 1.0f);
    setParamValue ("bassOn", 1.0f);
    return true;
}

bool EchoformProcessor::loadWavetableFile (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) 2048 * 256);
    juce::AudioBuffer<float> buf (1, len);
    r->read (&buf, 0, len, 0, true, false);
    auto t = Wavetable::fromAudio (buf.getReadPointer (0), len, r->sampleRate, f.getFileNameWithoutExtension());
    { const juce::SpinLock::ScopedLockType l (sampleLock); pendingTable = t; tablePending = true; }
    customTable = t; tableKeepAlive.add (t);
    return true;
}

const Wavetable* EchoformProcessor::tableForIndex (int index) const
{
    if (index == customWavetableIndex()) return customTable.get();
    return builtinWavetable (index);
}

SampleData::Ptr EchoformProcessor::makeSample (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path)
{
    SampleData::Ptr s = new SampleData();
    s->audio.setSize (2, audio.getNumSamples());
    s->audio.copyFrom (0, 0, audio, 0, 0, audio.getNumSamples());
    s->audio.copyFrom (1, 0, audio, audio.getNumChannels() > 1 ? 1 : 0, 0, audio.getNumSamples());
    s->sampleRate = sr; s->name = name; s->path = path;
    juce::SharedResourcePointer<MipBuilder> builder;
    builder->pool.addJob ([s]
    {
        s->buildMips ([] { auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob(); return job != nullptr && job->shouldExit(); });
    });
    return s;
}

void EchoformProcessor::startMatching (int quality)
{
    if (refMono.empty() || ! refAnalysis.valid) return;
    matcher.start (refMono, refRate, refAnalysis, synthValues(), quality, refExtras);
}

void EchoformProcessor::applyMatchResult (int index)
{
    auto res = matcher.results();
    if (! juce::isPositiveAndBelow (index, (int) res.size())) return;
    pushUndoSnapshot();
    if (auto t = res[(size_t) index].table)
    {
        // resynthesis result: the cycles cut from the reference become the custom wavetable
        t->name = T ("Resynthese: ") + refName;
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingTable = t; tablePending = true; }
        customTable = t; tableKeepAlive.add (t);
    }
    for (auto& [id, v] : res[(size_t) index].values)
    {
        auto* d = findDef (id);
        if (d == nullptr || juce::String (d->group) == "voice") continue;
        setParamValue (id, v);
    }
    setParamValue ("drift", 0.05f);
    setParamValue ("uniVoices", 1);        // the matcher works without unison: keeps the pitch unambiguous
    // stereo image like the original: the matcher works in mono, so width is set from the analysis.
    // Unison patches spread their voices, everything else gets the mono-compatible widener.
    {
        const float want = juce::jlimit (0.0f, 1.2f, refSide);
        const bool unison = getParamValue ("uniVoices") > 1.5f;
        if (unison) setParamValue ("uniWidth", juce::jlimit (0.0f, 1.0f, want * 1.6f));
        const float fx = want / (3.0f * std::max (0.05f, refHighShare)) * (unison ? 0.4f : 1.0f);
        setParamValue ("fxWidth", juce::jlimit (0.0f, 1.0f, want < 0.05f ? 0.0f : fx));
    }
    setParamValue ("lfoSync", 0.0f);
    setParamValue ("lfoDelay", 0.0f);
    // level: as loud as the original file when played at velocity 100 with the current velocity response
    {
        const float vs = getParamValue ("velSens");
        const float velGain = 1.0f - vs + vs * (100.0f / 127.0f);    // the matcher rendered without velocity response (gain 1)
        float db = res[(size_t) index].levelDb + juce::Decibels::gainToDecibels (refPeak) - juce::Decibels::gainToDecibels (velGain) - getParamValue ("master");
        // headroom: a long key press at velocity 100 stays below the safety clipper (no harsh distortion), full velocity just touches it
        if (const float hp = res[(size_t) index].heldPeak; hp > 0)
            db = std::min (db, juce::Decibels::gainToDecibels (1.0f / hp) - getParamValue ("master"));
        setParamValue ("synthLevel", juce::jlimit (-30.0f, 18.0f, db));
    }
    // Tuning: the match was searched at the reference's exact pitch (incl. its cent offset).
    // On the keyboard the patch must play in tune, so remove that offset from both oscillators:
    // the key that shows the detected note then sounds exactly that note.
    if (refAnalysis.pitched)
    {
        const float c = refAnalysis.cents;
        setParamValue ("oscAFine", juce::jlimit (-100.0f, 100.0f, getParamValue ("oscAFine") - c));
        setParamValue ("oscBFine", juce::jlimit (-100.0f, 100.0f, getParamValue ("oscBFine") - c));
    }
    // the reference already contains its own room/effects: recreate it dry
    setParamValue ("reverbMix", 0.0f);
    setParamValue ("delayMix", 0.0f);
    setParamValue ("chorusMix", 0.0f);
}

// =================================================================== state (Cubase project / .vstpreset)
void EchoformProcessor::writeSampleTree (juce::ValueTree& parent, const char* tag, const SampleData* smp)
{
    if (smp == nullptr) return;
    juce::ValueTree s (tag);
    s.setProperty ("name", smp->name, nullptr);
    s.setProperty ("path", smp->path, nullptr);
    s.setProperty ("rate", smp->sampleRate, nullptr);
    // embed the audio (FLAC) so the project stays self-contained
    if (smp->audio.getNumSamples() < (int) (smp->sampleRate * 60.0))
    {
        juce::MemoryBlock mb;
        {
            auto* mos = new juce::MemoryOutputStream (mb, false);
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (mos, smp->sampleRate, 2, 24, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (smp->audio, 0, smp->audio.getNumSamples());
            else delete mos;
        }
        s.setProperty ("flac", mb, nullptr);
    }
    parent.appendChild (s, nullptr);
}

SampleData::Ptr EchoformProcessor::readSampleTree (const juce::ValueTree& s)
{
    if (! s.isValid()) return nullptr;
    std::unique_ptr<juce::AudioFormatReader> r;
    if (auto* mb = s["flac"].getBinaryData(); mb != nullptr && mb->getSize() > 0)
    {
        juce::FlacAudioFormat flac;
        r.reset (flac.createReaderFor (new juce::MemoryInputStream (*mb, false), true));
    }
    if (r == nullptr && s["path"].toString().isNotEmpty())
        r.reset (formatManager.createReaderFor (juce::File (s["path"].toString())));
    if (r == nullptr) return nullptr;
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 120.0));
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    return makeSample (b, r->sampleRate, s["name"].toString(), s["path"].toString());
}

void EchoformProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLE"), nullptr);
    state.removeChild (state.getChildWithName ("KICK"), nullptr);
    state.removeChild (state.getChildWithName ("BASSSMP"), nullptr);
    writeSampleTree (state, "SAMPLE", currentSample.get());
    writeSampleTree (state, "KICK", kickSample.get());
    writeSampleTree (state, "BASSSMP", bassSample.get());
    state.removeChild (state.getChildWithName ("WAVETABLE"), nullptr);
    if (customTable != nullptr)
    {
        auto frames = customTable->rawFrames();
        juce::AudioBuffer<float> b (1, (int) frames.size() * Wavetable::size);
        for (size_t f = 0; f < frames.size(); ++f) b.copyFrom (0, (int) f * Wavetable::size, frames[f].data(), Wavetable::size);
        SampleData::Ptr sd = makeSample (b, 44100.0, customTable->name, {});
        writeSampleTree (state, "WAVETABLE", sd.get());
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void EchoformProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    auto s = tree.getChildWithName ("SAMPLE");
    auto k = tree.getChildWithName ("KICK");
    auto bsx = tree.getChildWithName ("BASSSMP");
    auto wt = tree.getChildWithName ("WAVETABLE");
    tree.removeChild (s, nullptr);
    tree.removeChild (k, nullptr);
    tree.removeChild (bsx, nullptr);
    tree.removeChild (wt, nullptr);
    apvts.replaceState (tree);
    currentProgram = juce::jlimit (0, juce::jmax (0, getNumPrograms() - 1), (int) tree.getProperty ("program", 0));
    // make sure every parameter really takes the stored value (bool/choice parameters holding an
    // in-between normalised value would otherwise be skipped as "unchanged")
    for (auto child : tree)
        if (auto* prm = apvts.getParameter (child["id"].toString()))
            if (child.hasProperty ("value"))
            {
                const float norm = prm->convertTo0to1 ((float) child["value"]);
                if (std::abs (prm->getValue() - norm) > 1.0e-6f) prm->setValueNotifyingHost (norm);
            }
    if (auto smp = readSampleTree (s))
    {
        const float root = getParamValue ("smpRoot"), fine = getParamValue ("smpFine");
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingSample = smp; samplePending = true; }
        auto mono = prepareMono (smp->audio, smp->sampleRate, 2.0);
        if (! mono.empty()) { auto a = analyseSound (mono, smp->sampleRate); smp->pitched = a.pitched; smp->detectedRoot = a.pitched ? a.midiNote : 60; }
        currentSample = smp; keepAlive.add (smp);
        juce::ignoreUnused (root, fine);
    }
    if (auto w = readSampleTree (wt))
    {
        auto t = Wavetable::fromAudio (w->audio.getReadPointer (0), w->audio.getNumSamples(), 44100.0, w->name);
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingTable = t; tablePending = true; }
        customTable = t; tableKeepAlive.add (t);
    }
    if (auto kk = readSampleTree (k))
    {
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingKick = kk; kickPending = true; }
        kickSample = kk; keepAlive.add (kk);
    }
    if (auto bb = readSampleTree (bsx))
    {
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingBassSmp = bb; bassSmpPending = true; }
        bassSample = bb; keepAlive.add (bb);
    }
}

juce::AudioProcessorEditor* EchoformProcessor::createEditor() { return new EchoformEditor (*this); }

#ifndef ECHOFORM_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EchoformProcessor(); }
#endif
