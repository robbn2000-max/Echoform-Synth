#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SampleLibrary.h"

using namespace ef;

EchoformProcessor::EchoformProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                                       .withInput ("Input", juce::AudioChannelSet::stereo(), false)
                                       .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)
                                       // full names: they become mixer channels and file names in Cubase, next to tracks called "Bass" and "Kick"
                                       .withOutput ("CELL Synth", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("CELL Sampler", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("CELL Bass", juce::AudioChannelSet::stereo(), false)
                                       .withOutput ("CELL Kick", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "ECHOFORM", createLayout())
{
    for (auto& d : paramDefs())
        raw[d.id] = apvts.getRawParameterValue (d.id);
    formatManager.registerBasicFormats();
    initBuiltinWavetables();
    live.init (apvts, raw);
    liveGetter = [this] (const char* id) { return live.get (id); };
    setFxMakeup (makeupFor (getParamValue ("reverbMix")));
    apvts.state.setProperty ("scSeen", false, nullptr);
    // a new instance starts dry: whatever is loaded first, a sample above all, must sound like itself
    if (auto* m = apvts.getParameter ("reverbMix")) m->setValueNotifyingHost (0.0f);
    setFxMakeup (1.0f);
    for (int i = 0; i < DrumEngine::numPads; ++i) { kit[(size_t) i].set.note = juce::jmin (127, 36 + i); padHit[(size_t) i].store (0.0f); }
    if (auto xml = juce::parseXML (settingsFile())) previewVol = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("previewVolume", 0.8));
    startTimerHz (4);
}

EchoformProcessor::~EchoformProcessor() { matcher.cancel(); stopTimer(); }

bool EchoformProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (const auto o = layouts.getChannelSet (false, i); ! o.isDisabled() && o != juce::AudioChannelSet::stereo()) return false;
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

// =================================================================== parameters on the audio thread
void EchoformProcessor::LiveParams::init (juce::AudioProcessorValueTreeState& state, const std::unordered_map<std::string, std::atomic<float>*>& raw)
{
    byName = &raw;
    for (auto& d : paramDefs())
    {
        source.push_back (raw.at (d.id)); now.push_back (d.def); target.push_back (d.def);
        smooth.push_back (d.type == PType::Float ? 1 : 0);
        range.push_back (state.getParameter (d.id)->getNormalisableRange());
    }
    movers.reserve (source.size());
}

bool EchoformProcessor::LiveParams::begin (bool snap)
{
    bool changed = snap;
    movers.clear();
    for (size_t i = 0; i < source.size(); ++i)
    {
        const float t = source[i]->load (std::memory_order_relaxed);
        if (t == target[i]) continue;
        changed = true; target[i] = t;
        if (snap || ! smooth[i]) now[i] = t;
        else movers.push_back ({ (int) i, range[i].convertTo0to1 (now[i]), range[i].convertTo0to1 (t) });
    }
    return changed;
}

void EchoformProcessor::LiveParams::advance (float where)
{
    for (auto& m : movers)
        now[(size_t) m.index] = where >= 1.0f ? target[(size_t) m.index]
                                              : range[(size_t) m.index].convertFrom0to1 (juce::jlimit (0.0f, 1.0f, m.from + (m.to - m.from) * where));
}

float EchoformProcessor::LiveParams::get (const char* id) const
{
    for (size_t h = (reinterpret_cast<uintptr_t> (id) * 2654435761u) >> 7;; ++h)
    {
        auto& s = slots[h & (slots.size() - 1)];
        if (s.key == id) return now[(size_t) s.index];
        if (s.key != nullptr) continue;
        // first use of this literal (happens in prepareToPlay, never while playing)
        auto it = byName->find (id);
        if (it == byName->end()) return 0.0f;
        s.index = (int) (std::find (source.begin(), source.end(), it->second) - source.begin()); s.key = id;
        return now[(size_t) s.index];
    }
}

void EchoformProcessor::applyLiveParams (double bpm)
{
    auto sp = makeSynthParams (liveGetter);
    if (sp.oscATable == customWavetableIndex()) sp.tableA = audioTable.get();
    if (sp.oscBTable == customWavetableIndex()) sp.tableB = audioTable.get();
    synth.setParams (sp);
    sampler.setParams (makeSamplerParams (liveGetter));
    auto bp = makeBassParams (liveGetter); bp.bpm = bpm; bass.setParams (bp);
}

void EchoformProcessor::setFxMakeup (float gain) { fxMakeup = gain; apvts.state.setProperty ("fxMakeup", gain, nullptr); }

double EchoformProcessor::getTailLengthSeconds() const
{
    double t = 0.2, release = 0;
    if (getParamValue ("synthOn") > 0.5f) release = std::max (release, (double) getParamValue ("ampR"));
    if (getParamValue ("smpOn") > 0.5f)   release = std::max (release, (double) getParamValue ("smpR"));
    if (getParamValue ("bassOn") > 0.5f)  release = std::max (release, (double) std::max (getParamValue ("bassR"), getParamValue ("kickDecay")));
    if (getParamValue ("delayMix") > 0.001f)
    {
        const double step = getParamValue ("delaySync") > 0.5f ? divisionToBeats ((int) getParamValue ("delayDiv")) * 60.0 / std::max (20.0, lastBpm > 0 ? lastBpm : 120.0)
                                                               : getParamValue ("delayTime") * 0.001;
        const double fb = juce::jlimit (0.001, 0.95, (double) getParamValue ("delayFb"));
        t += step * (1.0 + std::log (0.001) / std::log (fb));                    // until the echoes are 60 dB down
    }
    if (getParamValue ("reverbMix") > 0.001f) { const int k = (int) getParamValue ("reverbType"); t += 1.0 + (k == 2 || k == 5 ? 13.0 : 7.0) * getParamValue ("reverbSize") + 0.001 * getParamValue ("reverbPre"); }
    return juce::jlimit (0.2, 60.0, release + t);
}

void EchoformProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    live.begin (true); applyLiveParams (120.0); fxNow = makeFxParams (liveGetter); makeSidechainParams (liveGetter);
    for (auto* id : { "scaleOn", "scaleRoot", "scaleType", "scaleMode", "fxToSynth", "fxToSampler", "fxToBass", "synthChan", "smpChan", "bassChan", "master" }) live.get (id);
    synth.prepare (sampleRate);
    sampler.prepare (sampleRate);
    bass.prepare (sampleRate);
    synth.settle(); sampler.settle(); bass.settle();
    ducker.prepare (sampleRate);
    const int bs = juce::jmax (512, samplesPerBlock);
    for (auto* b : { &synthBuf, &smpBuf, &bassBuf, &kickBuf, &scBuf, &dryBuf }) b->setSize (2, bs);
    auditioning = false; auditionCut = false; auditionCmd = 0; auditionGain = 1; holdFade = 1; previewFade = 0;
    gains.assign ((size_t) bs, 1.0f); triggers.reserve (256);
    for (auto& ch : noteMap) for (auto& n : ch) n = -1;
    fx.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
    snapRequest = true; flushRequest = false; wasPlaying = false; expectedPpq = -1.0e9;
}

bool EchoformProcessor::isDirectOutActive (int which) const
{
    auto* b = getBus (false, which + 1);
    return b != nullptr && b->isEnabled();
}

void EchoformProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    if (synthBuf.getNumSamples() < n)
    {
        // host sent a bigger block than announced: grow (rare)
        for (auto* b : { &synthBuf, &smpBuf, &bassBuf, &kickBuf, &scBuf, &dryBuf }) b->setSize (2, n, false, false, true);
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

    // pick up newly loaded samples without blocking; an export has time to wait and must not miss them
    bool dirty = false;
    {
        const bool offline = isNonRealtime();
        if (offline) sampleLock.enter();
        const bool locked = offline || sampleLock.tryEnter();
        if (locked)
        {
            if (samplePending) { sampler.setSample (pendingSample); engineSample[0] = pendingSample; samplePending = false; }
            if (kickPending)   { bass.setKickSample (pendingKick); engineSample[1] = pendingKick; kickPending = false; }
            if (bassSmpPending) { bass.setBassSample (pendingBassSmp); engineSample[2] = pendingBassSmp; bassSmpPending = false; }
            if (bassPatchPending) { bass.setLibraryPatch (pendingBassPatch); bassPatchPending = false; }
            if (anyPadPending)
            {
                anyPadPending = false;
                for (int i = 0; i < DrumEngine::numPads; ++i)
                    if (padPending[(size_t) i]) { padPending[(size_t) i] = false; sampler.pads().setPad (i, kit[(size_t) i].set, kit[(size_t) i].smp); }
            }
            if (tablePending)  { audioTable = pendingTable; tablePending = false; dirty = true; }
            sampleLock.exit();
        }
        if (offline)
            for (auto& s : engineSample)
                for (int i = 0; s != nullptr && ! s->mipsReady.load (std::memory_order_acquire) && i < 5000; ++i) juce::Thread::sleep (1);
        if (offline) for (int i = 0; ! sampler.pads().ready() && i < 5000; ++i) juce::Thread::sleep (1);
    }

    lastBlockTime.store (juce::Time::getMillisecondCounter());
    int swap = swapState.load();
    if (swap == swapStart || flushRequest.exchange (false))
    {
        synth.killAll(); sampler.killAll(); bass.killAll(); fx.reset();
        snapRequest = true;
        if (swap == swapStart) { swapState.compare_exchange_strong (swap, swapNone); swap = swapNone; }
    }
    keyboardState.processNextMidiBuffer (midi, 0, n, true);

    // ---- listening: a key ends it, "pause" holds everything as it is
    bool keyPressed = false;
    for (const auto meta : midi) if (meta.getMessage().isNoteOn()) { keyPressed = true; break; }
    if (keyPressed && (auditioning.load() || previewPos.load() >= 0 || auditionCmd.load() != 0)) { endAudition (6.0f); auditioning = false; auditionCut = false; auditionGain = 1; holdFade = 1; auditionCmd = 0; previewStop = true; previewPaused = false; }
    if (const int cmd = auditionCmd.exchange (0); cmd == 1)
    {
        if (auditioning.load()) endAudition (4.0f);
        auditionCut = false; holdFade = 1;
        previewPaused = false; previewStop = true;
        const int note = auditionNoteReq.load(); const float v = auditionVel.load();
        synth.handleMidi (juce::MidiMessage::noteOn (juce::jmax (1, (int) live.get ("synthChan")), note, v));
        sampler.handleMidi (juce::MidiMessage::noteOn (juce::jmax (1, (int) live.get ("smpChan")), note, v));
        bass.handleMidi (juce::MidiMessage::noteOn (juce::jmax (1, (int) live.get ("bassChan")), note, v));
        auditionNoteNow = note; auditionLeft = (juce::int64) (auditionHold.load() * getSampleRate()); auditionReleased = false; auditioning = true;
        if (fx.isIdle()) auditionGain = previewGainFor (previewVol.load());
    }
    else if (cmd == 2 && auditioning.load()) { auditionCut = true; previewPaused = false; }
    if (anyPadHit.exchange (false))
        for (int i = 0; i < DrumEngine::numPads; ++i) if (const float v = padHit[(size_t) i].exchange (0.0f); v > 0) sampler.pads().hit (i, v);
    const bool hold = previewPaused.load() && auditioning.load() && midi.isEmpty();
    if (hold && holdFade <= 0.0f) { outputLevel.store (outputLevel.load() * 0.8f); return; }          // frozen: voices, effects and the clock of the note stand still

    // ---- where the song is
    double bpm = 120.0, songPpq = -1.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            const bool playing = pos->getIsPlaying();
            const auto ppq = pos->getPpqPosition();
            // playback starts, or the cursor jumps (cycle, locate): random phases begin anew, so every pass and every export match
            if (playing && (! wasPlaying || (ppq && std::abs (*ppq - expectedPpq) > 0.02))) { synth.restart(); sampler.restart(); bass.restart(); }
            wasPlaying = playing;
            if (playing && ppq)
            {
                songPpq = *ppq;
                bass.setTempo (bpm); bass.syncToSong (*ppq);
                expectedPpq = *ppq + n / getSampleRate() * bpm / 60.0;
            }
        }
    if (bpm != lastBpm) { lastBpm = bpm; synth.mod.bpm = bpm; dirty = true; }

    const bool snap = snapRequest.exchange (false);
    dirty = live.begin (snap) || dirty;
    constexpr int ctl = 64;                                  // moving controls take a step at least every 64 samples
    if (live.moving()) live.advance (std::min (1.0f, (float) ctl / (float) n));
    if (dirty)
    {
        applyLiveParams (bpm);
        if (synth.isIdle()) synth.settle();
        if (sampler.isIdle()) sampler.settle();
        if (bass.isIdle()) bass.settle();
    }
    const auto scp = makeSidechainParams (liveGetter);
    const bool scaleOn = live.get ("scaleOn") > 0.5f;
    const int scaleRoot = (int) live.get ("scaleRoot"), scaleType = (int) live.get ("scaleType"), scaleMode = (int) live.get ("scaleMode");
    const bool duck = (scp.source == 1 && haveSc) || scp.source == 2;

    auto showOutput = [&] (const float* l, const float* r)
    {
        int w = scopeWrite.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            scopeL[(size_t) w].store (l != nullptr ? l[i] : 0.0f, std::memory_order_relaxed);
            scopeR[(size_t) w].store (r != nullptr ? r[i] : 0.0f, std::memory_order_relaxed);
            w = (w + 1) & (scopeSize - 1);
        }
        scopeWrite.store (w, std::memory_order_relaxed);
        scopeCount.fetch_add (n, std::memory_order_release);
    };

    // ---- nothing to play and nothing ringing: a silent instance costs next to nothing
    if (auditioning.load() && auditionReleased && synth.isIdle() && sampler.isIdle() && bass.isIdle() && fx.isIdle()) auditioning = false;
    if (midi.isEmpty() && synth.isIdle() && sampler.isIdle() && bass.isIdle() && fx.isIdle() && previewPos.load() < 0 && swap == swapNone)
    {
        bass.skip (n);
        if (scp.source == 1 && haveSc) ducker.fromAudio (scBuf.getArrayOfReadPointers(), 2, n, scp, gains.data());     // the next note comes in ducked
        else if (scp.source == 2) { triggers.clear(); ducker.fromTriggers (triggers, n, scp, gains.data()); }
        duckDisplay.store (duck ? ducker.currentReduction() : 0.0f);
        live.finish(); if (dirty) { applyLiveParams (bpm); fxNow = makeFxParams (liveGetter); synth.settle(); sampler.settle(); bass.settle(); }
        outputLevel.store (outputLevel.load() * 0.8f);
        showOutput (nullptr, nullptr);
        return;
    }

    const bool kickApart = isDirectOutActive (outKick);
    for (auto* b : { &synthBuf, &smpBuf, &bassBuf }) b->clear (0, n);
    if (kickApart) kickBuf.clear (0, n);
    triggers.clear();

    int nextCtl = ctl;
    auto renderTo = [&] (int from, int to)
    {
        while (from < to)
        {
            if (live.moving() && from >= nextCtl)
            {
                nextCtl = from - from % ctl + ctl;
                live.advance (std::min (1.0f, (float) nextCtl / (float) n));
                applyLiveParams (bpm);
            }
            const int end = live.moving() ? std::min (to, nextCtl) : to, len = end - from;
            if (! synth.isIdle()) synth.render (synthBuf, from, len);
            if (! sampler.isIdle()) sampler.render (smpBuf, from, len);
            if (! bass.isIdle()) bass.render (bassBuf, from, len, kickApart ? &kickBuf : nullptr); else bass.skip (len);
            from = end;
        }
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
    if (auditioning.load() && ! auditionReleased)
    {
        if (auditionLeft < n - pos)
        {
            const int at = pos + (int) std::max<juce::int64> (0, auditionLeft);
            renderTo (pos, at); pos = at; auditionReleased = true;
            const int note = auditionNoteNow.load();
            synth.handleMidi (juce::MidiMessage::noteOff (juce::jmax (1, (int) live.get ("synthChan")), note));
            sampler.handleMidi (juce::MidiMessage::noteOff (juce::jmax (1, (int) live.get ("smpChan")), note));
            bass.handleMidi (juce::MidiMessage::noteOff (juce::jmax (1, (int) live.get ("bassChan")), note));
        }
        auditionLeft -= n;
    }
    renderTo (pos, n);
    if (dirty)
    {
        if (synth.isIdle()) synth.settle();
        if (sampler.isIdle()) sampler.settle();
        if (bass.isIdle()) bass.settle();
    }

    // ---- sidechain ducking
    if (duck)
    {
        if (scp.source == 1) ducker.fromAudio (scBuf.getArrayOfReadPointers(), 2, n, scp, gains.data());
        else ducker.fromTriggers (triggers, n, scp, gains.data());
        auto apply = [&] (juce::AudioBuffer<float>& b)
        {
            for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::multiply (b.getWritePointer (c), gains.data(), n);
        };
        if (scp.target == 0 || scp.target == 1) apply (synthBuf);
        if (scp.target == 0 || scp.target == 2) apply (smpBuf);
        if (scp.target == 0 || scp.target == 3) { apply (bassBuf); if (kickApart) apply (kickBuf); }
        duckDisplay.store (ducker.currentReduction());
    }
    else { ducker.reset(); duckDisplay.store (0.0f); }

    // ---- modules with an output of their own leave the main mix here: dry, but as loud as they were in it
    {
        const float to = juce::Decibels::decibelsToGain (live.get ("master"), -48.0f) * fxMakeup.load(), from = snap ? to : directGain;
        directGain = to;
        juce::AudioBuffer<float>* mods[] = { &synthBuf, &smpBuf, &bassBuf, &kickBuf };
        for (int i = 0; i < numDirectOuts; ++i)
        {
            if (! isDirectOutActive (i)) continue;
            auto bus = getBusBuffer (buffer, false, i + 1);
            for (int c = 0; c < std::min (2, bus.getNumChannels()); ++c)
            {
                bus.copyFromWithRamp (c, 0, mods[i]->getReadPointer (c), n, from, to);
                if (auto* d = bus.getWritePointer (c); bus.getMagnitude (c, 0, n) > 0.9f) for (int k = 0; k < n; ++k) d[k] = safetyClip (d[k]);
            }
            if (swap == swapFadeOut) bus.applyGainRamp (0, n, 1.0f, 0.0f); else if (swap == swapMuted) bus.clear();
            mods[i]->clear (0, n);
        }
    }

    juce::AudioBuffer<float> st (synthBuf.getArrayOfWritePointers(), 2, n);
    // modules may go past the effects
    const bool wetSynth = live.get ("fxToSynth") > 0.5f, wetSmp = live.get ("fxToSampler") > 0.5f, wetBass = live.get ("fxToBass") > 0.5f, around = ! (wetSynth && wetSmp && wetBass);
    if (around)
    {
        dryBuf.clear (0, n);
        for (int c = 0; c < 2; ++c)
        {
            if (! wetSynth) { dryBuf.addFrom (c, 0, synthBuf, c, 0, n); synthBuf.clear (c, 0, n); }
            if (! wetSmp) dryBuf.addFrom (c, 0, smpBuf, c, 0, n);
            if (! wetBass) dryBuf.addFrom (c, 0, bassBuf, c, 0, n);
        }
    }
    for (int c = 0; c < 2; ++c) { if (wetSmp) st.addFrom (c, 0, smpBuf, c, 0, n); if (wetBass) st.addFrom (c, 0, bassBuf, c, 0, n); }

    // ---- effects, in short steps while a control is on its way
    if (live.moving())
        for (int at = 0; at < n;)
        {
            const int len = std::min (2 * ctl, n - at);
            live.advance ((float) (at + len) / (float) n);
            fxNow = makeFxParams (liveGetter); fxNow.makeup = fxMakeup.load();
            juce::AudioBuffer<float> part (st.getArrayOfWritePointers(), 2, at, len);
            juce::AudioBuffer<float> partDry (dryBuf.getArrayOfWritePointers(), 2, at, len);
            fx.process (part, fxNow, bpm, songPpq >= 0 ? songPpq + at / getSampleRate() * bpm / 60.0 : -1.0, around ? &partDry : nullptr);
            at += len;
        }
    else
    {
        if (dirty) fxNow = makeFxParams (liveGetter);
        fxNow.makeup = fxMakeup.load();
        juce::AudioBuffer<float> all (dryBuf.getArrayOfWritePointers(), 2, n);
        fx.process (st, fxNow, bpm, songPpq, around ? &all : nullptr);
    }
    live.finish();
    // ---- volume and pause of a library sound that is being listened to
    {
        const float to = auditioning.load() ? previewGainFor (previewVol.load()) : 1.0f, hf = hold || auditionCut ? 0.0f : 1.0f;
        if (std::abs (to - auditionGain) > 1.0e-5f || std::abs (hf - holdFade) > 1.0e-5f || auditionGain != 1.0f)
        {
            const float step = 1.0f / (0.004f * (float) getSampleRate());
            for (int i = 0; i < n; ++i)
            {
                auditionGain += juce::jlimit (-step, step, to - auditionGain); holdFade += juce::jlimit (-step, step, hf - holdFade);
                for (int c = 0; c < 2; ++c) st.getWritePointer (c)[i] *= auditionGain * holdFade;
            }
            if (std::abs (to - auditionGain) < 1.0e-5f) auditionGain = to;
            // stopped: faded out together with its reverb, then everything starts from silence
            if (auditionCut && holdFade <= 0.0f) { synth.killAll(); sampler.killAll(); bass.killAll(); fx.reset(); auditionCut = false; auditioning = false; auditionReleased = true; auditionGain = 1; holdFade = 1; }
        }
    }
    // ---- files being listened to: past the effects, so a sample sounds like the sample
    if (previewPos.load() >= 0)
    {
        const juce::SpinLock::ScopedTryLockType l (previewLock);
        if (l.isLocked())
        {
            int p = previewPos.load(); const int len = previewBuf.getNumSamples();
            const double step = previewRate / getSampleRate(); const float g = previewGainFor (previewVol.load()) * 0.7f, fs = 1.0f / (0.004f * (float) getSampleRate());
            for (int i = 0; i < n && p >= 0; ++i)
            {
                const bool off = previewPaused.load (std::memory_order_relaxed) || previewStop.load (std::memory_order_relaxed);
                previewFade = juce::jlimit (0.0f, 1.0f, previewFade + (off ? -fs : fs));
                if (off && previewFade <= 0) { if (previewStop.load()) { p = -1; previewStop = false; } break; }
                if (p + 1 >= len) { p = -1; break; }
                for (int c = 0; c < 2; ++c) { const auto* d = previewBuf.getReadPointer (c); st.getWritePointer (c)[i] += (d[p] + (d[p + 1] - d[p]) * (float) previewFrac) * g * previewFade; }
                previewFrac += step; const int adv = (int) previewFrac; previewFrac -= adv; p += adv;
            }
            if (p >= 0 || previewPos.load() >= 0) previewPos.store (p);
        }
    }
    if (swap == swapFadeOut) { st.applyGainRamp (0, n, 1.0f, 0.0f); swapState.compare_exchange_strong (swap, swapMuted); }
    else if (swap == swapMuted) st.clear();

    if (out.getNumChannels() == 1)
    {
        out.copyFrom (0, 0, st, 0, 0, n); out.addFrom (0, 0, st, 1, 0, n); out.applyGain (0.5f);
    }
    else { out.copyFrom (0, 0, st, 0, 0, n); out.copyFrom (1, 0, st, 1, 0, n); }

    outputLevel.store (std::max (outputLevel.load() * 0.8f, buffer.getMagnitude (0, n)));
    showOutput (st.getReadPointer (0), st.getReadPointer (1));
    midi.clear();
}

bool EchoformProcessor::isSidechainConnected() const
{
    auto* b = getBus (true, 1);
    return b != nullptr && b->isEnabled();
}

// =================================================================== programs
void EchoformProcessor::applyFactorySound (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) factoryPresets().size())) return;
    resetSynthToDefaults();
    for (auto& [id, v] : factoryPresets()[(size_t) index].values) setParamValue (id, v);
    setFxMakeup (makeupFor (getParamValue ("reverbMix")));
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
    const SwapGuard guard (*this);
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
    step.makeup = fxMakeup; step.table = customTable; step.presetId = currentPresetId(); step.presetName = currentPresetName(); step.kit = kit; step.bassPatch = bassPatch;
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
    setFxMakeup (step.makeup);
    if (step.table != nullptr && step.table != customTable) useWavetable (step.table);
    if (step.bassPatch != bassPatch) setBassPatch (step.bassPatch);
    for (int i = 0; i < DrumEngine::numPads; ++i) { kit[(size_t) i] = step.kit[(size_t) i]; sendPad (i); }
    if (onKitChanged) onKitChanged();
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
    if (id.startsWith ("fxTo")) return false;               // which modules run through the effects is a choice of the project
    return isSynthParam (d) || g == "fx" || g == "bass" || g == "kick" || id == "smpOn" || id == "smpKit";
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
        if (isPatchParam (d) && juce::String (d.id) != "smpKit") setParamValue (d.id, d.def);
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
    v["synthOn"] = 1.0f; v["bassOn"] = 0.0f; v["smpOn"] = 0.0f; v.erase ("smpKit");        // the sampler is silent now, but stays in its mode
    for (auto& [id, x] : preset.values) v[id] = x;
    for (auto& [id, x] : v) setParamValue (id, x);
    setParamValue ("fxToSynth", 1.0f);
    setFxMakeup (makeupFor (v["reverbMix"]));
    setCurrentPreset (preset.id, preset.name);
    return true;
}

bool EchoformProcessor::saveUserPreset (const juce::File& f, const PresetInfo* meta)
{
    juce::ValueTree t ("ECHOFORM_PRESET");
    t.setProperty ("version", 2, nullptr);
    t.setProperty ("makeup", fxMakeup.load(), nullptr);
    if (meta != nullptr)
    {
        t.setProperty ("engine", getParamValue ("smpOn") > 0.5f ? (getParamValue ("smpKit") > 0.5f ? "kit" : "sampler") : (getParamValue ("synthOn") > 0.5f ? "synth" : "bass"), nullptr);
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
        writeWavetable (t);
    if (withSampler) writeSampleTree (t, "SAMPLE", currentSample.get());
    if (getParamValue ("smpOn") > 0.5f && getParamValue ("smpKit") > 0.5f) writeKit (t);
    if (getParamValue ("bassOn") > 0.5f && getParamValue ("bassLib") > 0.5f) writeBassPatch (t);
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
    if (auto kt = t.getChildWithName ("KIT"); kt.isValid()) readKit (kt);
    if (auto bt = t.getChildWithName ("BASSPATCH"); bt.isValid()) readBassPatch (bt);
    // presets from older versions list only synth and effects: everything else falls back to its default
    resetPatch();
    const bool old = (int) t["version"] < 2;
    for (auto c : t)
        if (c.hasType ("P") && ! (old && c["id"].toString() == "synthOn")) setParamValue (c["id"].toString(), (float) c["v"]);
    if (getParamValue ("smpOn") > 0.5f && ! t.getChildWithProperty ("id", "smpKit").isValid()) setParamValue ("smpKit", 0.0f);        // saved before there were pads
    setParamValue ("fxToSynth", 1.0f);
    if (getParamValue ("smpOn") > 0.5f) setParamValue ("fxToSampler", 1.0f);        // the effects belong to the saved sound
    setFxMakeup (t.hasProperty ("makeup") ? (float) t["makeup"] : makeupFor (getParamValue ("reverbMix")));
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
    setParamValue ("smpKit", 0.0f);
    keepSamplerDry();
    return true;
}

// The effects of a loaded library sound (its reverb above all) were made for that sound, not for a sample that joins it.
void EchoformProcessor::keepSamplerDry() { if (currentPresetId().isNotEmpty() && getParamValue ("synthOn") > 0.5f) setParamValue ("fxToSampler", 0.0f); }

void EchoformProcessor::getSamplerPlayPositions (juce::Array<float>& out) const { sampler.getPlayPositions (out); }

void EchoformProcessor::timerCallback()
{
    // The sidechain button in the host was pressed: listen to it, without a second switch to find. Once per project,
    // so a source that was switched off on purpose stays off.
    if (! (bool) apvts.state.getProperty ("scSeen", true) && isSidechainConnected())
    {
        apvts.state.setProperty ("scSeen", true, nullptr);
        if (getParamValue ("scSource") < 0.5f) setParamValue ("scSource", 1.0f);
    }
    if (saveSettingsAt != 0 && juce::Time::getMillisecondCounter() > saveSettingsAt)
    {
        saveSettingsAt = 0; auto xml = juce::parseXML (settingsFile()); if (xml == nullptr) xml = std::make_unique<juce::XmlElement> ("CELL");
        xml->setAttribute ("previewVolume", (double) previewVol.load()); xml->writeTo (settingsFile());
    }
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
    refRate = r->sampleRate; refName = f.getFileNameWithoutExtension(); refPath = f.getFullPathName();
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
    setParamValue ("smpOn", 1.0f); setParamValue ("smpKit", 0.0f); keepSamplerDry();
}

void EchoformProcessor::startPreview (juce::AudioBuffer<float>&& stereo, double rate)
{
    auditionCmd = 2;
    {
        const juce::SpinLock::ScopedLockType l (previewLock);
        std::swap (previewBuf, stereo); previewRate = rate; previewFrac = 0; previewFade = 0;
        previewPaused = false; previewStop = false; previewPos.store (previewBuf.getNumSamples() > 1 ? 0 : -1);
    }
}

static juce::AudioBuffer<float> asStereo (const juce::AudioBuffer<float>& b)
{
    juce::AudioBuffer<float> s (2, b.getNumSamples());
    for (int c = 0; c < 2; ++c) s.copyFrom (c, 0, b, std::min (c, b.getNumChannels() - 1), 0, b.getNumSamples());
    return s;
}

void EchoformProcessor::previewReference()
{
    if (refMono.empty()) return;
    startPreview (asStereo (refStereo), refRate);
}

void EchoformProcessor::previewSample (SampleData::Ptr s) { if (s != nullptr) startPreview (asStereo (s->audio), s->sampleRate); }

bool EchoformProcessor::previewFile (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) return false;
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 120.0));
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    startPreview (asStereo (buf), r->sampleRate);
    return true;
}

void EchoformProcessor::stopPreview() { previewStop = previewPos.load() >= 0; previewPaused = false; if (auditioning.load() || auditionCmd.load() == 1) auditionCmd = 2; if (juce::Time::getMillisecondCounter() - lastBlockTime.load() > 200) previewPos = -1; }

float EchoformProcessor::previewProgress() const
{
    const int p = previewPos.load(), len = previewBuf.getNumSamples();
    return p < 0 || len < 2 ? -1.0f : (float) p / (float) len;
}

void EchoformProcessor::seekPreview (float where)
{
    if (previewPos.load() < 0) return;
    const juce::SpinLock::ScopedLockType l (previewLock);
    previewPos.store (juce::jlimit (0, std::max (0, previewBuf.getNumSamples() - 2), (int) (where * (float) previewBuf.getNumSamples()))); previewFade = 0;
}

void EchoformProcessor::audition (int note, float velocity, float seconds) { auditionNoteReq = note; auditionVel = velocity; auditionHold = seconds; auditionCmd = 1; }

void EchoformProcessor::endAudition (float ms)
{
    if (! auditioning.load()) return;
    synth.fadeAll (ms); sampler.fadeAll (ms); bass.fadeAll (ms); auditionReleased = true;
}

juce::File EchoformProcessor::settingsFile()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("CELL");
    d.createDirectory(); return d.getChildFile ("Settings.xml");
}

void EchoformProcessor::setPreviewVolume (float v)
{
    v = juce::jlimit (0.0f, 1.0f, v); if (v == previewVol.load()) return;
    previewVol = v; saveSettingsAt = juce::Time::getMillisecondCounter() + 600;         // written by the timer, not on every pixel of the drag
}

// =================================================================== drum sampler
void EchoformProcessor::sendPad (int i)
{
    const juce::SpinLock::ScopedLockType l (sampleLock);
    padPending[(size_t) i] = true; anyPadPending = true;
}

void EchoformProcessor::setPadSettings (int i, const PadSettings& p) { { const juce::SpinLock::ScopedLockType l (sampleLock); kit[(size_t) i].set = p; } sendPad (i); }

void EchoformProcessor::setPadSample (int i, SampleData::Ptr s, const juce::String& category, const juce::String& origin)
{
    if (! juce::isPositiveAndBelow (i, DrumEngine::numPads)) return;
    if (s != nullptr) keepAlive.addIfNotAlreadyThere (s);
    if (kit[(size_t) i].smp != nullptr) keepAlive.addIfNotAlreadyThere (kit[(size_t) i].smp);
    {
        const juce::SpinLock::ScopedLockType l (sampleLock);
        auto& p = kit[(size_t) i]; p.smp = s; p.category = category; p.origin = origin;
        p.set.start = 0; p.set.end = 1;
    }
    sendPad (i);
    if (onKitChanged) onKitChanged();
}

bool EchoformProcessor::loadPadFile (int i, const juce::File& f, juce::String& error)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr) { error = T ("Dateiformat wird nicht unterstützt: ") + f.getFileName(); return false; }
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 60.0));
    if (len < 32) { error = T ("Die Datei ist zu kurz oder still."); return false; }
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    const auto name = f.getFileNameWithoutExtension();
    pushUndoSnapshot();
    setPadSample (i, makeSample (buf, r->sampleRate, name, f.getFullPathName()), SampleLibrary::padCategory (name), T ("Datei"));
    setParamValue ("smpOn", 1.0f); setParamValue ("smpKit", 1.0f); keepSamplerDry();
    return true;
}

SampleData::Ptr EchoformProcessor::renderPreset (const PresetInfo& p, double maxSeconds)
{
    if (recorder == nullptr) { recorder = std::make_unique<EchoformProcessor>(); recorder->setNonRealtime (true); }
    auto& r = *recorder; const double sr = getSampleRate() > 0 ? juce::jlimit (44100.0, 96000.0, getSampleRate()) : 48000.0; constexpr int bs = 512;
    r.setPlayConfigDetails (0, 2, sr, bs);
    if (! r.loadLibraryPreset (p)) return nullptr;
    r.undoStack.clear(); r.prepareToPlay (sr, bs);
    juce::AudioBuffer<float> b (2, bs), all (2, (int) (maxSeconds * sr)); juce::MidiBuffer m; all.clear();
    for (int i = 0; i < 2; ++i) { b.clear(); m.clear(); r.processBlock (b, m); }
    const int off = (int) (p.hold * sr); int len = 0, quiet = 0; bool playing = true; float peak = 0;
    for (int at = 0; at + bs <= all.getNumSamples(); at += bs)
    {
        b.clear(); m.clear();
        if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, p.note, 1.0f), 0);
        if (playing && off < at + bs) { m.addEvent (juce::MidiMessage::noteOff (1, p.note), juce::jlimit (0, bs - 1, off - at)); playing = false; }
        r.processBlock (b, m);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, at, b, c, 0, bs);
        const float g = b.getMagnitude (0, bs); peak = std::max (peak, g);
        if (g > std::max (3.0e-5f, peak * 1.0e-4f)) { len = at + bs; quiet = 0; } else if (! playing && (quiet += bs) > (int) (0.15 * sr)) break;
    }
    if (len == 0) return nullptr;
    juce::AudioBuffer<float> cut (2, len); const int fade = std::min (len, (int) (0.01 * sr));
    for (int c = 0; c < 2; ++c) { cut.copyFrom (c, 0, all, c, 0, len); cut.applyGainRamp (c, len - fade, fade, 1.0f, 0.0f); }
    return makeSample (cut, sr, p.name, {});
}

bool EchoformProcessor::loadPadPreset (int i, const PresetInfo& p, bool undoable)
{
    auto s = renderPreset (p); if (s == nullptr) return false;
    if (undoable) pushUndoSnapshot();
    setPadSample (i, s, p.category, "Library");
    if (p.category == "Hi-Hat") { auto set = kit[(size_t) i].set; if (set.choke == 0) { set.choke = 1; setPadSettings (i, set); } }     // open and closed hats cut each other
    setParamValue ("smpOn", 1.0f); setParamValue ("smpKit", 1.0f); keepSamplerDry();
    return true;
}

void EchoformProcessor::clearPad (int i)
{
    pushUndoSnapshot();
    const int note = kit[(size_t) i].set.note; PadSettings fresh; fresh.note = note;
    { const juce::SpinLock::ScopedLockType l (sampleLock); kit[(size_t) i].set = fresh; }
    setPadSample (i, nullptr, {}, {});
}

void EchoformProcessor::copyPad (int from, int to)
{
    if (from == to || kit[(size_t) from].smp == nullptr) return;
    pushUndoSnapshot();
    const auto src = kit[(size_t) from]; const int note = kit[(size_t) to].set.note;
    { const juce::SpinLock::ScopedLockType l (sampleLock); kit[(size_t) to] = src; kit[(size_t) to].set.note = note; }
    sendPad (to); if (onKitChanged) onKitChanged();
}

void EchoformProcessor::swapPads (int a, int b)
{
    if (a == b) return;
    pushUndoSnapshot();
    {
        // the keys stay where they are, the sounds change places
        const juce::SpinLock::ScopedLockType l (sampleLock);
        std::swap (kit[(size_t) a], kit[(size_t) b]); std::swap (kit[(size_t) a].set.note, kit[(size_t) b].set.note);
    }
    sendPad (a); sendPad (b); if (onKitChanged) onKitChanged();
}

void EchoformProcessor::clearKit()
{
    pushUndoSnapshot();
    for (int i = 0; i < DrumEngine::numPads; ++i)
    {
        PadSettings fresh; fresh.note = juce::jmin (127, 36 + i);
        if (kit[(size_t) i].smp != nullptr) keepAlive.addIfNotAlreadyThere (kit[(size_t) i].smp);
        { const juce::SpinLock::ScopedLockType l (sampleLock); kit[(size_t) i] = {}; kit[(size_t) i].set = fresh; }
        sendPad (i);
    }
    if (onKitChanged) onKitChanged();
}

int EchoformProcessor::freePad (int from) const
{
    for (int k = 0; k < DrumEngine::numPads; ++k) { const int i = (from + k) % DrumEngine::numPads; if (kit[(size_t) i].smp == nullptr) return i; }
    return -1;
}

int EchoformProcessor::padForNote (int note) const { for (int i = 0; i < DrumEngine::numPads; ++i) if (kit[(size_t) i].set.note == note && kit[(size_t) i].smp != nullptr) return i; return -1; }

void EchoformProcessor::hitPad (int i, float v) { stopPreview(); padHit[(size_t) i].store (juce::jlimit (0.01f, 1.0f, v)); anyPadHit = true; }

void EchoformProcessor::writeKit (juce::ValueTree& parent) const
{
    juce::ValueTree t ("KIT");
    for (int i = 0; i < DrumEngine::numPads; ++i)
    {
        const auto& p = kit[(size_t) i]; const auto& s = p.set;
        if (p.smp == nullptr && s.note == juce::jmin (127, 36 + i)) continue;
        juce::ValueTree c ("PAD"); c.setProperty ("i", i, nullptr); c.setProperty ("note", s.note, nullptr); c.setProperty ("choke", s.choke, nullptr);
        c.setProperty ("cat", p.category, nullptr); c.setProperty ("from", p.origin, nullptr);
        for (auto& [id, v] : { std::pair<const char*, float> { "level", s.level }, { "pan", s.pan }, { "tune", s.tune }, { "a", s.attack }, { "d", s.decay }, { "s", s.start }, { "e", s.end }, { "f", s.filter }, { "dr", s.drive }, { "v", s.vel } }) c.setProperty (id, v, nullptr);
        c.setProperty ("rev", s.reverse, nullptr); c.setProperty ("gate", s.gate, nullptr); c.setProperty ("mute", s.mute, nullptr);
        writeSampleTree (c, "SAMPLE", p.smp.get());
        t.appendChild (c, nullptr);
    }
    if (t.getNumChildren() > 0) parent.appendChild (t, nullptr);
}

void EchoformProcessor::readKit (const juce::ValueTree& t)
{
    std::array<Pad, DrumEngine::numPads> k;
    for (int i = 0; i < DrumEngine::numPads; ++i) k[(size_t) i].set.note = juce::jmin (127, 36 + i);
    for (auto c : t)
    {
        const int i = c.getProperty ("i", -1); if (! juce::isPositiveAndBelow (i, DrumEngine::numPads)) continue;
        auto& p = k[(size_t) i]; auto& s = p.set;
        s.note = juce::jlimit (0, 127, (int) c["note"]); s.choke = c["choke"]; p.category = c["cat"].toString(); p.origin = c["from"].toString();
        s.level = c["level"]; s.pan = c["pan"]; s.tune = c["tune"]; s.attack = c["a"]; s.decay = c["d"]; s.start = c["s"]; s.end = c["e"]; s.filter = c["f"]; s.drive = c["dr"]; s.vel = c["v"];
        s.reverse = c["rev"]; s.gate = c["gate"]; s.mute = c["mute"];
        p.smp = readSampleTree (c.getChildWithName ("SAMPLE")); if (p.smp != nullptr) keepAlive.addIfNotAlreadyThere (p.smp);
    }
    for (auto& p : kit) if (p.smp != nullptr) keepAlive.addIfNotAlreadyThere (p.smp);
    {
        const juce::SpinLock::ScopedLockType l (sampleLock);
        std::swap (kit, k); padPending.fill (true); anyPadPending = true;
    }
    if (onKitChanged) juce::MessageManager::callAsync ([this, alive = std::weak_ptr<int> (lifeToken)] { if (! alive.expired() && onKitChanged) onKitChanged(); });
}

// =================================================================== library bass in the Bass-Labor
void EchoformProcessor::setBassPatch (std::shared_ptr<BassPatch> p)
{
    bassPatch = p; if (p == nullptr) return;
    auto sp = makeSynthParams ([&p] (const char* id) { auto it = p->values.find (id); if (it != p->values.end()) return it->second; auto* d = findDef (id); return d != nullptr ? d->def : 0.0f; });
    // sounds with reverb were levelled with the make-up gain of the effects, which a sound inside the Bass-Labor does not get
    { const auto it = p->values.find ("reverbMix"); const float m = it != p->values.end() ? it->second : findDef ("reverbMix")->def; if (m > 0.001f) sp.level += 6.02f + 20.0f * std::log10 (1.0f - 0.35f * m); }
    const juce::SpinLock::ScopedLockType l (sampleLock);
    pendingBassPatch = sp; bassPatchPending = true;
}

bool EchoformProcessor::applyLibraryBass (const PresetInfo& info)
{
    auto p = std::make_shared<BassPatch>(); p->id = info.id; p->name = info.name;
    if (info.isFactory()) for (auto& [id, v] : info.values) p->values[id] = v;
    else
    {
        // own presets: only sounds made by the synth fit in here
        auto xml = juce::XmlDocument::parse (info.file); if (xml == nullptr) return false;
        for (auto* c : xml->getChildWithTagNameIterator ("P")) p->values[c->getStringAttribute ("id")] = (float) c->getDoubleAttribute ("v");
        if (auto it = p->values.find ("synthOn"); it != p->values.end() && it->second < 0.5f) return false;
        if (p->values.count ("oscATable") && (int) p->values["oscATable"] == customWavetableIndex()) return false;
    }
    const SwapGuard guard (*this);
    pushUndoSnapshot();
    auto get = [&p] (const char* id) { auto it = p->values.find (id); return it != p->values.end() ? it->second : findDef (id)->def; };
    // everything of the Bass-Labor that would colour the sound goes to neutral, the rest shows the values of the patch
    for (auto& d : paramDefs())
    {
        const juce::String grp (d.group), id (d.id);
        if ((grp == "bass" || grp == "kick") && id != "bassChan" && id != "bassKeyLow" && id != "bassKeyHigh" && id != "bassLevel" && id != "kickLevel") setParamValue (id, d.def);
    }
    auto set = [&] (const char* id, float v) { auto* d = findDef (id); setParamValue (id, juce::jlimit (d->min, d->max, v)); };
    set ("bassLib", 1); set ("kickOn", 0); set ("bassA", get ("ampA")); set ("bassDecay", get ("ampD")); set ("bassS", get ("ampS")); set ("bassR", get ("ampR"));
    set ("bassDrop", get ("dropAmt")); set ("bassDropTime", get ("dropTime")); set ("bassCutoff", get ("cutoff")); set ("bassReso", get ("reso")); set ("bassFltEnv", get ("fltEnv"));
    set ("bassGlide", get ("glide")); set ("bassGlideMode", get ("voiceMode") == 1 ? 1.0f : 0.0f); set ("bassMono", get ("voiceMode") > 0 ? 1.0f : 0.0f); set ("bassBend", get ("bendRange"));
    set ("bassShape", get ("oscAWave")); set ("reeseDetune", get ("uniDetune")); set ("reeseWidth", get ("uniWidth")); set ("bassDrive", get ("fltDrive")); set ("bassDistType", 0);
    // a bass guitar is half amplifier: that part of the rack comes along, and a synth playing next to it goes past it
    const bool amp = get ("drvOn") > 0.5f;
    if (amp || getParamValue ("drvOn") > 0.5f)
        for (auto& d : paramDefs()) if (juce::String (d.group) == "fx") for (auto* pre : { "drv", "comp", "gate", "eq", "trn" }) if (juce::String (d.id).startsWith (pre)) setParamValue (d.id, amp ? get (d.id) : d.def);
    if (amp) { setParamValue ("fxToBass", 1.0f); if (getParamValue ("synthOn") > 0.5f) setParamValue ("fxToSynth", 0.0f); }
    setBassPatch (p);
    setParamValue ("bassOn", 1.0f);
    if (onPresetLoaded) onPresetLoaded();
    return true;
}

void EchoformProcessor::writeBassPatch (juce::ValueTree& parent) const
{
    if (bassPatch == nullptr) return;
    juce::ValueTree t ("BASSPATCH"); t.setProperty ("id", bassPatch->id, nullptr); t.setProperty ("name", bassPatch->name, nullptr);
    for (auto& [id, v] : bassPatch->values) { juce::ValueTree c ("V"); c.setProperty ("id", id, nullptr); c.setProperty ("v", v, nullptr); t.appendChild (c, nullptr); }
    parent.appendChild (t, nullptr);
}

void EchoformProcessor::readBassPatch (const juce::ValueTree& t)
{
    if (! t.isValid()) return;
    auto p = std::make_shared<BassPatch>(); p->id = t["id"].toString(); p->name = t["name"].toString();
    for (auto c : t) p->values[c["id"].toString()] = (float) c["v"];
    setBassPatch (p);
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

SampleData::Ptr EchoformProcessor::makeSample (const juce::AudioBuffer<float>& audio, double sr, const juce::String& name, const juce::String& path, juce::MemoryBlock flac, bool forPlaying)
{
    SampleData::Ptr s = new SampleData();
    s->audio.setSize (2, audio.getNumSamples());
    s->audio.copyFrom (0, 0, audio, 0, 0, audio.getNumSamples());
    s->audio.copyFrom (1, 0, audio, audio.getNumChannels() > 1 ? 1 : 0, 0, audio.getNumSamples());
    s->sampleRate = sr; s->name = name; s->path = path; s->flac = std::move (flac);
    if (! forPlaying) return s;
    juce::SharedResourcePointer<MipBuilder> builder;
    builder->pool.addJob ([s]
    {
        s->buildMips ([] { auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob(); return job != nullptr && job->shouldExit(); });
        encodeFlac (*s);                                    // ready before the host saves for the first time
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
        // the widener makes a side signal of 3w / (1 + 0.8w) times the share of the sound above 150 Hz: solved for w
        const float fx = want / std::max (0.15f, 3.0f * std::max (0.05f, refHighShare) - 0.8f * want) * (unison ? 0.4f : 1.0f);
        setParamValue ("fxWidthMode", 0.0f);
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
    setParamValue ("reverbMix", 0.0f); setFxMakeup (1.0f);
    setParamValue ("delayMix", 0.0f);
    setParamValue ("chorusMix", 0.0f);
}

// =================================================================== state (Cubase project / .vstpreset)
void EchoformProcessor::encodeFlac (SampleData& s)
{
    const juce::ScopedLock l (s.flacLock);
    if (s.flac.getSize() > 0 || s.audio.getNumSamples() == 0 || s.audio.getNumSamples() > (int) (s.sampleRate * maxEmbedSeconds)) return;
    auto* mos = new juce::MemoryOutputStream (s.flac, false);
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::AudioFormatWriter> w (flac.createWriterFor (mos, s.sampleRate, 2, 24, {}, 0));
    if (w != nullptr) w->writeFromAudioSampleBuffer (s.audio, 0, s.audio.getNumSamples());
    else delete mos;
}

void EchoformProcessor::writeSampleTree (juce::ValueTree& parent, const char* tag, SampleData* smp)
{
    if (smp == nullptr) return;
    juce::ValueTree s (tag);
    s.setProperty ("name", smp->name, nullptr);
    s.setProperty ("path", smp->path, nullptr);
    s.setProperty ("rate", smp->sampleRate, nullptr);
    // embed the audio (FLAC) so the project stays self-contained
    encodeFlac (*smp);
    if (const juce::ScopedLock l (smp->flacLock); smp->flac.getSize() > 0) s.setProperty ("flac", smp->flac, nullptr);
    parent.appendChild (s, nullptr);
}

void EchoformProcessor::writeWavetable (juce::ValueTree& parent)
{
    if (customTable == nullptr) return;
    if (tableAsSample == nullptr || tableAsSampleOf != customTable)
    {
        auto frames = customTable->rawFrames();
        juce::AudioBuffer<float> b (1, (int) frames.size() * Wavetable::size);
        for (size_t f = 0; f < frames.size(); ++f) b.copyFrom (0, (int) f * Wavetable::size, frames[f].data(), Wavetable::size);
        tableAsSample = makeSample (b, 44100.0, customTable->name, {}, {}, false);
        tableAsSampleOf = customTable;
    }
    writeSampleTree (parent, "WAVETABLE", tableAsSample.get());
}

SampleData::Ptr EchoformProcessor::readSampleTree (const juce::ValueTree& s)
{
    if (! s.isValid()) return nullptr;
    std::unique_ptr<juce::AudioFormatReader> r;
    juce::MemoryBlock embedded;
    if (auto* mb = s["flac"].getBinaryData(); mb != nullptr && mb->getSize() > 0)
    {
        juce::FlacAudioFormat flac;
        r.reset (flac.createReaderFor (new juce::MemoryInputStream (*mb, false), true));
        if (r != nullptr && r->lengthInSamples <= (juce::int64) (r->sampleRate * 120.0)) embedded = *mb;       // saving again needs no new encoding
    }
    if (r == nullptr && s["path"].toString().isNotEmpty())
        r.reset (formatManager.createReaderFor (juce::File (s["path"].toString())));
    if (r == nullptr) return nullptr;
    const int len = (int) std::min (r->lengthInSamples, (juce::int64) (r->sampleRate * 120.0));
    juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    return makeSample (b, r->sampleRate, s["name"].toString(), s["path"].toString(), std::move (embedded));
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
    for (auto* tag : { "KIT", "BASSPATCH" }) state.removeChild (state.getChildWithName (tag), nullptr);
    writeKit (state); writeBassPatch (state);
    state.removeChild (state.getChildWithName ("WAVETABLE"), nullptr);
    writeWavetable (state);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

juce::ValueTree EchoformProcessor::defaultState()
{
    EchoformProcessor fresh;
    auto t = fresh.apvts.copyState();
    for (auto c : t) if (auto* d = findDef (c["id"].toString())) c.setProperty ("value", d->def, nullptr);      // presets name only what differs from the defaults
    t.removeProperty ("crt", nullptr); t.removeProperty ("uiScale", nullptr);        // a sound does not change the window
    return t;
}

void EchoformProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    const SwapGuard guard (*this);                          // a preset chosen in the host while playing: fade, change in silence
    auto tree = juce::ValueTree::fromXml (*xml);
    auto s = tree.getChildWithName ("SAMPLE");
    auto k = tree.getChildWithName ("KICK");
    auto bsx = tree.getChildWithName ("BASSSMP");
    auto wt = tree.getChildWithName ("WAVETABLE");
    auto kt = tree.getChildWithName ("KIT"), bt = tree.getChildWithName ("BASSPATCH");
    tree.removeChild (kt, nullptr); tree.removeChild (bt, nullptr);
    tree.removeChild (s, nullptr);
    tree.removeChild (k, nullptr);
    tree.removeChild (bsx, nullptr);
    tree.removeChild (wt, nullptr);
    for (auto* look : { "crt", "uiScale" })                 // presets carry no window settings: keep the current ones
        if (! tree.hasProperty (look) && apvts.state.hasProperty (look)) tree.setProperty (look, apvts.state[look], nullptr);
    if (! tree.hasProperty ("scSeen")) tree.setProperty ("scSeen", true, nullptr);          // project from an older version: leave its sidechain alone
    apvts.replaceState (tree);
    tree.removeProperty ("program", nullptr);
    // make sure every parameter really takes the stored value (bool/choice parameters holding an
    // in-between normalised value would otherwise be skipped as "unchanged")
    for (auto child : tree)
        if (auto* prm = apvts.getParameter (child["id"].toString()))
            if (child.hasProperty ("value"))
            {
                const float norm = prm->convertTo0to1 ((float) child["value"]);
                if (std::abs (prm->getValue() - norm) > 1.0e-6f) prm->setValueNotifyingHost (norm);
            }
    setFxMakeup (tree.hasProperty ("fxMakeup") ? (float) tree["fxMakeup"] : makeupFor (getParamValue ("reverbMix")));
    if (auto smp = readSampleTree (s))
    {
        const float root = getParamValue ("smpRoot"), fine = getParamValue ("smpFine");
        { const juce::SpinLock::ScopedLockType l (sampleLock); pendingSample = smp; samplePending = true; }
        auto mono = prepareMono (smp->audio, smp->sampleRate, 2.0);
        if (! mono.empty()) { auto a = analyseSound (mono, smp->sampleRate); smp->pitched = a.pitched; smp->detectedRoot = a.pitched ? a.midiNote : 60; }
        currentSample = smp; keepAlive.add (smp);
        juce::ignoreUnused (root, fine);
    }
    readKit (kt); readBassPatch (bt);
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
    // a preset chosen in the host's browser: the open window shows its name at once
    juce::MessageManager::callAsync ([this, alive = std::weak_ptr<int> (lifeToken)] { if (! alive.expired() && onPresetLoaded) onPresetLoaded(); });
}

juce::AudioProcessorEditor* EchoformProcessor::createEditor() { return new EchoformEditor (*this); }

#ifndef ECHOFORM_TEST_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EchoformProcessor(); }
#endif
