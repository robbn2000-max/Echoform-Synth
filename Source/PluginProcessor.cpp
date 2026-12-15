#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace ef;

EchoformProcessor::EchoformProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ECHOFORM", createLayout())
{
    for (auto& d : paramDefs())
        raw[d.id] = apvts.getRawParameterValue (d.id);
    formatManager.registerBasicFormats();
    startTimerHz (4);
}

EchoformProcessor::~EchoformProcessor() { matcher.cancel(); stopTimer(); }

bool EchoformProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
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
    fx.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
}

void EchoformProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (buffer.getNumChannels() == 0 || n == 0) return;

    // pick up a newly loaded sample without blocking
    {
        const juce::SpinLock::ScopedTryLockType l (sampleLock);
        if (l.isLocked() && samplePending) { sampler.setSample (pendingSample); samplePending = false; }
    }

    keyboardState.processNextMidiBuffer (midi, 0, n, true);

    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto b = pos->getBpm()) bpm = *b;
    synth.mod.bpm = bpm;

    auto g = getter();
    synth.setParams (makeSynthParams (g));
    sampler.setParams (makeSamplerParams (g));

    int pos = 0;
    for (const auto meta : midi)
    {
        const int t = juce::jlimit (0, n, meta.samplePosition);
        if (t > pos) { synth.render (buffer, pos, t - pos); sampler.render (buffer, pos, t - pos); pos = t; }
        const auto msg = meta.getMessage();
        synth.handleMidi (msg);
        sampler.handleMidi (msg);
    }
    if (pos < n) { synth.render (buffer, pos, n - pos); sampler.render (buffer, pos, n - pos); }

    // preview of the imported reference sound
    if (previewPos.load() >= 0)
    {
        const juce::SpinLock::ScopedTryLockType l (previewLock);
        if (l.isLocked())
        {
            int p = previewPos.load();
            const double step = refRate / getSampleRate();
            for (int i = 0; i < n && p >= 0; ++i)
            {
                if (p + 1 >= (int) previewBuf.size()) { p = -1; break; }
                const float s = previewBuf[(size_t) p] + (previewBuf[(size_t) p + 1] - previewBuf[(size_t) p]) * (float) previewFrac;
                for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.getWritePointer (c)[i] += s * 0.5f;
                previewFrac += step;
                const int adv = (int) previewFrac; previewFrac -= adv; p += adv;
            }
            previewPos.store (p);
        }
    }

    if (buffer.getNumChannels() == 1)
    {
        juce::AudioBuffer<float> st (2, n);
        st.copyFrom (0, 0, buffer, 0, 0, n); st.copyFrom (1, 0, buffer, 0, 0, n);
        fx.process (st, makeFxParams (g), bpm);
        buffer.copyFrom (0, 0, st, 0, 0, n); buffer.addFrom (0, 0, st, 1, 0, n); buffer.applyGain (0.5f);
    }
    else fx.process (buffer, makeFxParams (g), bpm);

    outputLevel.store (std::max (outputLevel.load() * 0.8f, buffer.getMagnitude (0, n)));
    midi.clear();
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
    resetSynthToDefaults();
    for (auto& [id, v] : factoryPresets()[(size_t) index].values) setParamValue (id, v);
    if (onPresetLoaded) juce::MessageManager::callAsync ([this] { if (onPresetLoaded) onPresetLoaded(); });
}

void EchoformProcessor::resetSynthToDefaults()
{
    for (auto& d : paramDefs())
        if ((isSynthParam (d) && juce::String (d.id) != "synthChan" && juce::String (d.id) != "synthOn" && juce::String (d.id) != "synthLevel")
            || juce::String (d.group) == "fx")
            setParamValue (d.id, d.def);
}

void EchoformProcessor::setParamValue (const juce::String& id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        const auto norm = p->convertTo0to1 (realValue);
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
    std::vector<float> snap;
    for (auto& d : paramDefs())
        if (isSynthParam (d) || juce::String (d.group) == "fx")
            snap.push_back (apvts.getParameter (d.id)->getValue());
    undoStack.push_back (std::move (snap));
    if (undoStack.size() > 64) undoStack.erase (undoStack.begin());
}

bool EchoformProcessor::undo()
{
    if (undoStack.empty()) return false;
    auto snap = undoStack.back(); undoStack.pop_back();
    size_t i = 0;
    for (auto& d : paramDefs())
        if (isSynthParam (d) || juce::String (d.group) == "fx")
        {
            auto* p = apvts.getParameter (d.id);
            p->beginChangeGesture(); p->setValueNotifyingHost (snap[i++]); p->endChangeGesture();
        }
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
juce::File EchoformProcessor::userPresetFolder()
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Echoform").getChildFile ("Presets");
    f.createDirectory();
    return f;
}

bool EchoformProcessor::saveUserPreset (const juce::File& f)
{
    juce::ValueTree t ("ECHOFORM_PRESET");
    t.setProperty ("version", 1, nullptr);
    for (auto& d : paramDefs())
        if (isSynthParam (d) || juce::String (d.group) == "fx")
        {
            juce::ValueTree p ("P"); p.setProperty ("id", d.id, nullptr); p.setProperty ("v", getParamValue (d.id), nullptr);
            t.appendChild (p, nullptr);
        }
    if (auto xml = t.createXml()) return xml->writeTo (f);
    return false;
}

bool EchoformProcessor::loadUserPreset (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("ECHOFORM_PRESET")) return false;
    pushUndoSnapshot();
    auto t = juce::ValueTree::fromXml (*xml);
    for (auto c : t) setParamValue (c["id"].toString(), (float) c["v"]);
    return true;
}

// =================================================================== sampler loading
void EchoformProcessor::loadSamplerBuffer (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path)
{
    SampleData::Ptr s = new SampleData();
    s->audio.setSize (2, audio.getNumSamples());
    s->audio.copyFrom (0, 0, audio, 0, 0, audio.getNumSamples());
    s->audio.copyFrom (1, 0, audio, audio.getNumChannels() > 1 ? 1 : 0, 0, audio.getNumSamples());
    s->sampleRate = sr; s->name = name; s->path = path;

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
    return true;
}

void EchoformProcessor::getSamplerPlayPositions (juce::Array<float>& out) const { sampler.getPlayPositions (out); }

void EchoformProcessor::timerCallback()
{
    // release samples that are no longer used by the audio thread
    for (int i = keepAlive.size(); --i >= 0;)
        if (keepAlive.getObjectPointerUnchecked (i) != currentSample.get() && keepAlive.getObjectPointerUnchecked (i)->getReferenceCount() == 1)
        {
            const juce::SpinLock::ScopedLockType l (sampleLock);
            if (! samplePending || pendingSample.get() != keepAlive.getObjectPointerUnchecked (i))
                keepAlive.remove (i);
        }
}

// =================================================================== reference import
bool EchoformProcessor::importReference (const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 20.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    auto mono = prepareMono (buf, r->sampleRate, 6.0);
    if (mono.size() < 1024) { error = T ("Die Datei ist zu kurz oder still."); return false; }
    stopPreview();
    matcher.cancel();
    {
        const juce::SpinLock::ScopedLockType l (previewLock);
        refMono = std::move (mono);
        previewBuf = refMono;
        previewPos.store (-1);
    }
    refRate = r->sampleRate; refName = f.getFileNameWithoutExtension(); refPath = f.getFullPathName();
    refAnalysis = analyseSound (refMono, refRate);
    return true;
}

void EchoformProcessor::referenceToSampler()
{
    if (refPath.isNotEmpty())
    {
        juce::String err;
        if (loadSamplerFile (juce::File (refPath), err)) return;
    }
    if (refMono.empty()) return;
    juce::AudioBuffer<float> b (1, (int) refMono.size());
    b.copyFrom (0, 0, refMono.data(), (int) refMono.size());
    loadSamplerBuffer (b, refRate, refName, {});
}

void EchoformProcessor::previewReference()
{
    if (refMono.empty()) return;
    previewFrac = 0;
    previewPos.store (0);
}

void EchoformProcessor::startMatching (int quality)
{
    if (refMono.empty() || ! refAnalysis.valid) return;
    matcher.start (refMono, refRate, refAnalysis, synthValues(), quality);
}

void EchoformProcessor::applyMatchResult (int index)
{
    auto res = matcher.results();
    if (! juce::isPositiveAndBelow (index, (int) res.size())) return;
    pushUndoSnapshot();
    for (auto& [id, v] : res[(size_t) index].values)
    {
        auto* d = findDef (id);
        if (d == nullptr || juce::String (d->group) == "voice") continue;
        setParamValue (id, v);
    }
    setParamValue ("drift", 0.05f);
    setParamValue ("lfoSync", 0.0f);
    setParamValue ("lfoDelay", 0.0f);
}

// =================================================================== state (Cubase project / .vstpreset)
void EchoformProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("SAMPLE"), nullptr);
    if (currentSample != nullptr)
    {
        juce::ValueTree s ("SAMPLE");
        s.setProperty ("name", currentSample->name, nullptr);
        s.setProperty ("path", currentSample->path, nullptr);
        s.setProperty ("rate", currentSample->sampleRate, nullptr);
        // embed the audio (FLAC) so the project stays self-contained
        if (currentSample->audio.getNumSamples() < (int) (currentSample->sampleRate * 60.0))
        {
            juce::MemoryBlock mb;
            {
                auto* mos = new juce::MemoryOutputStream (mb, false);
                juce::FlacAudioFormat flac;
                std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (mos, currentSample->sampleRate, 2, 24, {}, 0));
                if (w != nullptr) w->writeFromAudioSampleBuffer (currentSample->audio, 0, currentSample->audio.getNumSamples());
                else delete mos;
            }
            s.setProperty ("flac", mb, nullptr);
        }
        state.appendChild (s, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void EchoformProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    auto s = tree.getChildWithName ("SAMPLE");
    tree.removeChild (s, nullptr);
    apvts.replaceState (tree);
    if (s.isValid())
    {
        const float root = getParamValue ("smpRoot"), fine = getParamValue ("smpFine");
        bool ok = false;
        if (auto* mb = s["flac"].getBinaryData(); mb != nullptr && mb->getSize() > 0)
        {
            juce::FlacAudioFormat flac;
            std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (*mb, false), true));
            if (r != nullptr)
            {
                juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                loadSamplerBuffer (b, r->sampleRate, s["name"].toString(), s["path"].toString());
                ok = true;
            }
        }
        if (! ok && s["path"].toString().isNotEmpty())
        {
            juce::String err;
            ok = loadSamplerFile (juce::File (s["path"].toString()), err);
        }
        // keep the stored tuning rather than the re-detected one
        setParamValue ("smpRoot", root); setParamValue ("smpFine", fine);
    }
}

juce::AudioProcessorEditor* EchoformProcessor::createEditor() { return new EchoformEditor (*this); }

#ifndef ECHOFORM_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EchoformProcessor(); }
#endif
