#include "SynthEngine.h"
#include "Wavetable.h"

namespace ef
{
static constexpr int kCtrl = 16; // control rate divider

void SynthVoice::prepare (double sampleRate) { sr = sampleRate; f1.reset(); f2.reset(); }

void SynthVoice::start (int n, float vel, float startPitch, bool retrigger, uint32_t seed)
{
    note = n; velocity = vel; targetPitch = (float) n; held = true; sustained = false;
    currentPitch = startPitch < 0 ? (float) n : startPitch;
    if (! active || retrigger)
    {
        if (! active)
        {
            phaseA = phaseB = phaseSub = 0; f1.reset(); f2.reset();
            rng.seed (seed); driftValue = driftTarget = 0; lastB = 0;
        }
        lfoPhase = 0; lfoTime = 0; lfoSh = rng.nextBi();
        amp.noteOn(); mod.noteOn();
    }
    active = true; ctrlCounter = 0;
}

inline float SynthVoice::renderWave (float t, float dt, float wave) const
{
    const float w = std::clamp (wave, 0.0f, 1.0f) * 4.0f;
    const int seg = std::min (3, (int) w);
    const float fr = w - (float) seg;
    auto sine = [t] { return std::sin (kTwoPi * t); };
    auto tri  = [t] { return t < 0.25f ? 4.0f * t : (t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f); };
    auto saw  = [t, dt] { float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f; return 2.0f * t2 - 1.0f - polyBlep (t2, dt); };
    auto pulse = [t, dt] (float pw)
    {
        float v = t < pw ? 1.0f : -1.0f;
        v += polyBlep (t, dt);
        float t2 = t - pw; if (t2 < 0) t2 += 1.0f;
        v -= polyBlep (t2, dt);
        return v;
    };
    switch (seg)
    {
        case 0:  return fr <= 0.0f ? sine() : sine() * (1.0f - fr) + tri() * fr;
        case 1:  return tri() * (1.0f - fr) + saw() * fr;
        case 2:  return saw() * (1.0f - fr) + pulse (0.5f) * fr;
        default: return pulse (0.5f - 0.42f * fr);
    }
}

void SynthVoice::render (float* out, int n, const SynthParams& p, const ModState& m)
{
    if (! active) return;
    const float fsr = (float) sr;
    amp.set (p.ampA, p.ampD, p.ampS, p.ampR, fsr);
    mod.set (p.modA, p.modD, p.modS, p.modR, fsr);

    const float velGain = 1.0f - p.velSens + p.velSens * velocity;
    const float modVel  = 1.0f - 0.5f * p.velSens + 0.5f * p.velSens * velocity;

    float lfoHz = p.lfoRate;
    if (p.lfoSync) lfoHz = (float) (m.bpm / 60.0 / divisionToBeats (p.lfoDiv));

    const float wheel = std::max (m.wheel, m.pressure) * p.wheelAmount;
    float waveA = p.oscAWave, fmBase = p.fmAmount, vib = p.lfoPitch, fltWheel = 0;
    switch (p.wheelTarget)
    {
        case 0: fltWheel = wheel * 4.0f; break;
        case 1: vib = std::min (1.0f, vib + wheel); break;
        case 2: fmBase = std::min (1.0f, fmBase + wheel); break;
        default: waveA = std::min (1.0f, waveA + wheel); break;
    }

    const float glideCoef = p.glide <= 0.0005f ? 0.0f : std::exp (-1.0f / (p.glide * 0.25f * fsr / kCtrl));
    const float bendSemis = m.bend * p.bendRange;
    float modEnv = mod.v, curWaveA = waveA, curMix = p.oscMix, fmIdx = 0, lfoDepthFade = 1;
    float tremolo = 1;

    for (int i = 0; i < n; ++i)
    {
        if (ctrlCounter-- <= 0)
        {
            ctrlCounter = kCtrl - 1;
            const float dtc = (float) kCtrl / fsr;
            // glide
            currentPitch = glideCoef > 0 ? targetPitch + (currentPitch - targetPitch) * glideCoef : targetPitch;
            // drift
            if (rng.next01() < 0.02f) driftTarget = rng.nextBi();
            driftValue += (driftTarget - driftValue) * 0.002f;
            // lfo
            lfoTime += dtc;
            lfoDepthFade = p.lfoDelay <= 0.001f ? 1.0f : std::clamp (lfoTime / p.lfoDelay, 0.0f, 1.0f);
            lfoPhase += lfoHz * dtc;
            if (lfoPhase >= 1.0f) { lfoPhase -= std::floor (lfoPhase); lfoSh = rng.nextBi(); }
            switch (p.lfoWave)
            {
                case 0:  lfoValue = std::sin (kTwoPi * lfoPhase); break;
                case 1:  lfoValue = 1.0f - 4.0f * std::abs (lfoPhase - 0.5f); break;
                case 2:  lfoValue = 1.0f - 2.0f * lfoPhase; break;
                case 3:  lfoValue = lfoPhase < 0.5f ? 1.0f : -1.0f; break;
                default: lfoValue = lfoSh; break;
            }
            const float lfo = lfoValue * lfoDepthFade;
            modEnv = mod.v * modVel;

            float pitchA = currentPitch + p.oscAOct * 12.0f + p.oscASemi + p.oscAFine * 0.01f + bendSemis
                         + vib * vib * 1.0f * lfo + p.pitchEnv * std::abs (p.pitchEnv) * 48.0f * modEnv
                         + p.drift * 0.25f * driftValue;
            float pitchB = pitchA - p.oscAOct * 12.0f - p.oscASemi - p.oscAFine * 0.01f
                         + p.oscBOct * 12.0f + p.oscBSemi + p.oscBFine * 0.01f - p.drift * 0.12f * driftValue;
            const float nyq = fsr * 0.5f;
            incA   = std::min (midiToHz (pitchA), nyq) / fsr;
            incB   = std::min (midiToHz (pitchB), nyq) / fsr;
            incSub = incA * 0.5f;
            curWaveA = std::clamp (waveA + p.waveEnv * modEnv, 0.0f, 1.0f);
            curMix   = std::clamp (p.oscMix + p.mixEnv * modEnv, 0.0f, 1.0f);
            float fm = std::clamp (fmBase + p.fmEnv * modEnv, 0.0f, 1.0f);
            fmIdx = fm * fm * 2.5f;
            const float warpFacA = p.oscAWarpMode == 1 ? 1.0f + 7.0f * p.oscAWarp : 1.0f;
            const float warpFacB = p.oscBWarpMode == 1 ? 1.0f + 7.0f * p.oscBWarp : 1.0f;
            levelA = Wavetable::levelFor (incA * (1.0f + fmIdx) * warpFacA);
            levelB = Wavetable::levelFor (incB * warpFacB);

            float cutOct = p.fltEnv * 7.0f * modEnv + p.fltKey * (currentPitch - 60.0f) / 12.0f
                         + p.lfoFilter * 3.0f * lfo + fltWheel;
            const float fc = p.cutoff * std::exp2 (cutOct);
            f1.set (fc, p.reso, fsr);
            f2.set (fc, p.reso * 0.6f, fsr);
            tremolo = 1.0f - p.lfoAmp * 0.5f * (1.0f - lfo);
        }

        // oscillator B
        const float tb = p.oscBWarpMode > 0 ? warpPhase ((float) phaseB, p.oscBWarpMode, p.oscBWarp) : (float) phaseB;
        float b = (p.oscBType == 1 && p.tableB != nullptr) ? p.tableB->lookup (tb, p.oscBWave, levelB) : renderWave (tb, incB, p.oscBWave);
        if (p.oscBNoise > 0) b = b * (1.0f - p.oscBNoise) + rng.nextBi() * p.oscBNoise;
        phaseB += incB; if (phaseB >= 1.0) phaseB -= 1.0;

        // oscillator A (phase modulated by B)
        float ta = (float) phaseA + fmIdx * b;
        ta -= std::floor (ta);
        if (p.oscAWarpMode > 0) ta = warpPhase (ta, p.oscAWarpMode, p.oscAWarp);
        float a = (p.oscAType == 1 && p.tableA != nullptr) ? p.tableA->lookup (ta, curWaveA, levelA) : renderWave (ta, incA * (1.0f + fmIdx), curWaveA);
        if (p.oscANoise > 0) a = a * (1.0f - p.oscANoise) + rng.nextBi() * p.oscANoise;
        phaseA += incA; if (phaseA >= 1.0) phaseA -= 1.0;

        float sub = std::sin (kTwoPi * (float) phaseSub);
        phaseSub += incSub; if (phaseSub >= 1.0) phaseSub -= 1.0;

        float x = a * (1.0f - curMix) + b * curMix + sub * p.subLevel;

        if (p.fltDrive > 0)
        {
            const float dg = 1.0f + p.fltDrive * 6.0f;
            x = fastTanh (x * dg) / std::sqrt (dg);
        }

        float lp, bp, hp, y;
        f1.process (x, lp, bp, hp);
        switch (p.fltMode)
        {
            case 0:  y = lp; break;
            case 1:  { float lp2, bp2, hp2; f2.process (lp, lp2, bp2, hp2); y = lp2; break; }
            case 2:  y = bp * (f1.k * 0.5f + 0.5f); break;
            case 3:  y = hp; break;
            default: y = lp + hp; break;
        }

        const float e = amp.next();
        mod.next();
        out[i] += y * e * velGain * tremolo * 0.35f;
        if (! amp.active()) { active = false; mod.reset(); break; }
    }
}

// ============================================================ engine
void SynthEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& v : voices) { v.prepare (sampleRate); v.kill(); }
    heldNotes.clear(); heldNotes.reserve (128);
    scratch.assign (4096, 0.0f);
    gain.reset (sampleRate, 0.03); gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.level));
}

int SynthEngine::activeVoiceCount() const
{
    int c = 0; for (auto& v : voices) c += v.isActive() ? 1 : 0; return c;
}

void SynthEngine::allNotesOff()
{
    for (auto& v : voices) v.release();
    heldNotes.clear(); sustainPedal = false;
}

void SynthEngine::handleMidi (const juce::MidiMessage& m)
{
    if (params.channel > 0 && m.getChannel() != params.channel) return;
    if (m.isNoteOn())                 noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())           noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())        mod.bend = (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isControllerOfType (1)) mod.wheel = m.getControllerValue() / 127.0f;
    else if (m.isChannelPressure())   mod.pressure = m.getChannelPressureValue() / 127.0f;
    else if (m.isSustainPedalOn())    sustainPedal = true;
    else if (m.isSustainPedalOff())
    {
        sustainPedal = false;
        for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
}

SynthVoice* SynthEngine::findVoiceFor (int)
{
    for (auto& v : voices) if (! v.isActive()) return &v;
    // steal: prefer released voices, oldest first
    SynthVoice* best = nullptr;
    for (auto& v : voices)
        if (! v.held && (best == nullptr || v.age < best->age)) best = &v;
    if (best) return best;
    for (auto& v : voices) if (best == nullptr || v.age < best->age) best = &v;
    return best;
}

void SynthEngine::noteOn (int note, float vel)
{
    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
    heldNotes.push_back (note);
    const float startPitch = (params.glide > 0.0005f && lastPitch >= 0) ? lastPitch : -1.0f;

    if (params.voiceMode == 0)
    {
        auto* v = findVoiceFor (note);
        v->start (note, vel, startPitch, true, seedCounter++ * 2654435761u);
        v->age = ++ageCounter;
    }
    else
    {
        auto& v = voices[0];
        for (int i = 1; i < maxVoices; ++i) voices[i].kill();
        const bool overlapping = v.isActive() && v.held && heldNotes.size() > 1;
        if (params.voiceMode == 2 && overlapping) { v.glideTo (note); }
        else
        {
            float sp = -1.0f;
            if (params.voiceMode == 1 && params.glide > 0.0005f && lastPitch >= 0)
                sp = v.isActive() ? v.currentPitch : lastPitch;
            v.start (note, vel, sp, true, seedCounter++ * 2654435761u);
        }
        v.age = ++ageCounter;
    }
    lastPitch = (float) note;
}

void SynthEngine::noteOff (int note)
{
    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), note), heldNotes.end());
    if (params.voiceMode == 0)
    {
        for (auto& v : voices)
            if (v.isActive() && v.held && v.note == note)
            {
                if (sustainPedal) { v.sustained = true; v.held = false; }
                else v.release();
            }
        return;
    }
    auto& v = voices[0];
    if (! v.isActive() || v.note != note) return;
    if (! heldNotes.empty()) { v.glideTo (heldNotes.back()); lastPitch = (float) heldNotes.back(); }
    else if (sustainPedal) { v.sustained = true; v.held = false; }
    else v.release();
}

void SynthEngine::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    gain.setTargetValue (params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f);
    if ((int) scratch.size() < num) scratch.resize ((size_t) num);
    std::fill (scratch.begin(), scratch.begin() + num, 0.0f);
    bool any = false;
    for (auto& v : voices)
        if (v.isActive()) { v.render (scratch.data(), num, params, mod); any = true; }
    if (! any && ! gain.isSmoothing()) return;
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : nullptr;
    for (int i = 0; i < num; ++i)
    {
        const float s = scratch[(size_t) i] * gain.getNextValue();
        l[i] += s; if (r) r[i] += s;
    }
}

void SynthEngine::renderNote (const SynthParams& p, int note, float velocity, int holdSamples,
                              int totalSamples, double sampleRate, float* out)
{
    SynthVoice v;
    v.prepare (sampleRate);
    v.start (note, velocity, -1.0f, true, 0xC0FFEEu);
    ModState m;
    std::fill (out, out + totalSamples, 0.0f);
    int pos = 0;
    while (pos < totalSamples && v.isActive())
    {
        int n = std::min (256, totalSamples - pos);
        if (pos < holdSamples) n = std::min (n, holdSamples - pos);
        v.render (out + pos, n, p, m);
        pos += n;
        if (pos == holdSamples) v.release();
    }
}
} // namespace ef
