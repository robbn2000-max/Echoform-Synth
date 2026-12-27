#include "BassEngine.h"

namespace ef
{
void BassVoice::start (int n, float vel, float fromPitch, const BassParams& p, uint32_t seed)
{
    note = n; velocity = vel; held = true; sustained = false; fading = 0; fadeGain = 1;
    targetPitch = (float) n; currentPitch = fromPitch < 0 ? (float) n : fromPitch;
    if (! active) { for (auto& x : ph) x = 0; subPh = 0; fl.reset(); fr.reset(); rng.seed (seed); distPrevL = distPrevR = 0; }
    // randomise reese phases a little for a fresh beat pattern per note
    for (int i = 0; i < 4; ++i) ph[i] = rng.next01();
    t = 0; kickT = 0; releaseAt = -1; kickPh = 0; kickPos = 0; smpPos = 0;
    if (! active) layerPh = 0;
    kickActive = p.kickOn;
    delaySamples = (int) (p.offsetMs * 0.001 * sr);
    amp.reset();           // amp starts after the offset
    active = true;
}

// Hard clip and wavefolder have sharp corners that fold back into the audio band. Both are evaluated with first-order
// antiderivative anti-aliasing: the mean of the curve between this and the previous input instead of one point on it.
static inline float clipF (float u) { const float a = std::abs (u); return a <= 1.0f ? 0.5f * u * u : a - 0.5f; }   // integral of clamp(u,-1,1)
static inline float foldTri (float u) { float w = std::fmod (u + 1.0f, 4.0f); if (w < 0) w += 4.0f; return 1.0f - std::abs (w - 2.0f); }
static inline float foldF (float u)                                                                                   // integral of foldTri
{
    float w = std::fmod (u + 1.0f, 4.0f); if (w < 0) w += 4.0f;
    return w <= 2.0f ? 0.5f * w * w - w : 3.0f * w - 0.5f * w * w - 4.0f;
}
template <typename Fn, typename AntiFn>
static inline float adaa (float u, float& prev, Fn fn, AntiFn anti)
{
    const float du = u - prev;
    const float y = std::abs (du) > 1.0e-3f ? (anti (u) - anti (prev)) / du : fn (0.5f * (u + prev));
    prev = u;
    return y;
}

static inline float distortRaw (float x, int type, float drive, float& hold, int& count, float& prev)
{
    switch (type)
    {
        case 0: { const float g = 1.0f + drive * 9.0f; prev = x * g; return fastTanh (x * g) / fastTanh (std::min (g, 3.0f)); }
        case 1:
        {
            const float g = 1.0f + drive * 14.0f;
            return adaa (x * g, prev, [] (float u) { return std::clamp (u, -1.0f, 1.0f); }, clipF) * 0.85f;
        }
        case 2:
        {
            const float g = 1.0f + drive * 6.0f;
            return adaa (x * g, prev, foldTri, foldF) * 0.9f;
        }
        default:
        {
            const float q = std::exp2 (12.0f - drive * 9.0f);
            const int holdLen = 1 + (int) (drive * drive * 12.0f);
            if (count-- <= 0) { count = holdLen - 1; hold = std::round (x * q) / q; }
            return hold;
        }
    }
}

// fades the drive in over the first 5 % so turning it up from zero never jumps in level
static inline float distort (float x, int type, float drive, float& hold, int& count, float& prev)
{
    if (drive <= 0.0005f) { count = 0; prev = 0.0f; return x; }
    const float y = distortRaw (x, type, drive, hold, count, prev);
    return drive >= 0.05f ? y : x + (y - x) * (drive / 0.05f);
}

void BassVoice::render (float* outL, float* outR, int n, const BassParams& p, const SampleData* ks, float* kickL, float* kickR, float bendSemis,
                        const SampleData* bs, const BassMod* mod)
{
    if (! active) return;
    const float fsr = (float) sr;
    amp.set (p.a, p.decay, p.s, p.r, fsr);
    const float glideCoef = p.glide <= 0.0005f ? 0.0f : std::exp (-1.0f / (p.glide * 0.25f * fsr));
    const float velGain = 0.5f + 0.5f * velocity;
    const float dropTau = std::max (0.002f, p.dropTime) * fsr;
    const float kickTau = std::max (0.02f, p.kickDecay) * fsr / 6.9f;
    const float fenvTau = std::max (0.02f, p.decay * 0.4f) * fsr;
    const float kickTuneRatio = std::exp2 (p.kickTune / 12.0f);

    for (int i = 0; i < n; ++i, ++t)
    {
        // ---------------- kick layer
        float kick = 0, kickEnv = 0;
        if (kickActive)
        {
            if (p.kickSource == 1 && ks != nullptr && ks->audio.getNumSamples() > 0)
            {
                const int len = ks->audio.getNumSamples();
                const double kInc = kickTuneRatio * ks->sampleRate / sr;
                const int km = ks->mipFor (kInc);                    // tuned up: band-limited copy
                const double kSc = SampleData::mipScale (km);
                const float a = hermite (ks->mipData (km, 0), ks->mipLength (km), kickPos * kSc);
                const float b = hermite (ks->mipData (km, 1), ks->mipLength (km), kickPos * kSc);
                kick = 0.5f * (a + b);
                kickPos += kInc;
                kickEnv = std::exp (-(float) kickT / kickTau);
                if (kickPos >= len) kickActive = false;
            }
            else
            {
                const float tt = (float) kickT;
                kickEnv = std::exp (-tt / kickTau);
                const float f = p.kickTone * kickTuneRatio * (1.0f + p.kickPunch * 7.0f * std::exp (-tt / (0.03f * fsr)));
                kickPh += f / fsr; if (kickPh >= 1.0) kickPh -= 1.0;
                kick = std::sin (kTwoPi * (float) kickPh) * kickEnv;
                kick += rng.nextBi() * p.kickClick * std::exp (-tt / (0.0025f * fsr)) * 0.8f;
                kick = fastTanh (kick * 1.4f);
                if (kickEnv < 1.0e-4f) kickActive = false;
            }
            ++kickT;
            kickL[i] += kick; kickR[i] += kick;
        }

        if (mod != nullptr && mod->kickEnv != nullptr) mod->kickEnv[i] = std::max (mod->kickEnv[i], kickEnv);
        if (fading > 0) { fadeGain *= fading; if (fadeGain < 1.0e-4f) { kill(); return; } }

        // ---------------- bass body
        if (t == delaySamples) amp.noteOn();
        if (releaseAt >= 0 && t > delaySamples && t >= releaseAt) { amp.noteOff(); releaseAt = -1; }
        if (t < delaySamples) continue;
        const int bt = t - delaySamples;

        currentPitch = glideCoef > 0 ? targetPitch + (currentPitch - targetPitch) * glideCoef : targetPitch;
        float pitch = currentPitch + p.oct * 12.0f + bendSemis;
        if (p.mode == 1) pitch += p.drop * std::exp (-(float) bt / dropTau);
        const float f0 = std::min (midiToHz (pitch), fsr * 0.45f);
        const float inc = f0 / fsr;

        // controls (smoothed per sample when the engine provides them)
        const float shape    = mod ? mod->shape[i]    : p.shape;
        const float drive    = mod ? mod->drive[i]    : p.drive;
        const float subShape = mod ? mod->subShape[i] : p.subShape;
        const float subLevel = mod ? mod->subLevel[i] : p.subLevel;
        const float smpLevel = mod ? mod->smpLevel[i] : p.smpLevel;
        const float move     = mod ? mod->move[i]     : p.move;
        const float width    = mod ? mod->width[i]    : p.width;
        const float detune   = mod ? mod->detune[i]   : p.detune;
        const float det = detune * detune * 0.6f; // semitones

        float L = 0, R = 0;
        // sample layer (before filter and drive, so it takes on the bass character)
        if (p.smpOn && bs != nullptr && bs->audio.getNumSamples() > 0)
        {
            const int len = bs->audio.getNumSamples();
            if (bt == 0) smpPos = p.smpStart * len;
            if (smpPos < len - 1)
            {
                const float ratio = std::exp2 ((pitch - p.oct * 12.0f - (float) p.smpRoot + (float) p.smpTune) / 12.0f);
                const double sInc = ratio * bs->sampleRate / sr;
                const int sm = bs->mipFor (sInc);                    // played above its root: band-limited copy
                const double sSc = SampleData::mipScale (sm);
                const float a = hermite (bs->mipData (sm, 0), bs->mipLength (sm), smpPos * sSc);
                const float b = hermite (bs->mipData (sm, 1), bs->mipLength (sm), smpPos * sSc);
                L += a * smpLevel; R += b * smpLevel;
                smpPos += sInc;
            }
        }
        if (p.lib) {}                         // the body comes from the library patch (see BassEngine::render)
        else if (p.mode <= 1)
        {
            const float sn = std::sin (kTwoPi * (float) subPh);
            float x;
            if (shape < 0.5f)
            {
                const float tph = (float) subPh;
                const float tri = tph < 0.25f ? 4 * tph : (tph < 0.75f ? 2 - 4 * tph : 4 * tph - 4);
                const float m = shape * 2.0f;
                x = sn * (1 - m) + tri * m;
            }
            else
            {
                const float g = 1.0f + (shape - 0.5f) * 16.0f;
                x = fastTanh (sn * g) / fastTanh (g);
            }
            subPh += inc; if (subPh >= 1.0) subPh -= 1.0;
            L += x; R += x;
        }
        else
        {
            movePh += (0.05f + move * 1.5f) / fsr; if (movePh >= 1.0f) movePh -= 1.0f;
            const float wob = 1.0f + 0.5f * move * std::sin (kTwoPi * movePh);
            static const float offs[4] = { -1.0f, -0.33f, 0.33f, 1.0f };
            for (int k = 0; k < 4; ++k)
            {
                const float ik = inc * std::exp2 (offs[k] * det * wob / 12.0f);
                const float tp = (float) ph[k];
                const float saw = 2.0f * tp - 1.0f - polyBlep (tp, ik);
                ph[k] += ik; if (ph[k] >= 1.0) ph[k] -= 1.0;
                const float pan = 0.5f + (k % 2 == 0 ? -0.5f : 0.5f) * width;
                L += saw * (1.0f - pan) * 0.5f; R += saw * pan * 0.5f;
            }
            const float sub = std::sin (kTwoPi * (float) subPh) * (0.3f + 0.7f * shape);
            subPh += inc * 0.5f; if (subPh >= 1.0) subPh -= 1.0;
            L += sub; R += sub;
        }

        if ((bt & 15) == 0)
        {
            const float fenv = std::exp (-(float) bt / fenvTau);
            const float wob = mod != nullptr && mod->lfo != nullptr ? mod->lfo[i] * p.lfoAmt * 4.0f : 0.0f;   // up to +-4 octaves
            const float cut = mod ? mod->cutoff[i] : p.cutoff;
            const float fc = juce::jlimit (20.0f, fsr * 0.45f, cut * std::exp2 (p.fltEnv * 5.0f * fenv + wob));
            fl.set (fc, p.reso, fsr); fr.set (fc, p.reso, fsr);
        }
        float lp, bp, hp;
        fl.process (L, lp, bp, hp); L = lp;
        fr.process (R, lp, bp, hp); R = lp;
        L = distort (L, p.distType, drive, crushHold, crushCount, distPrevL);
        R = p.distType == 3 ? L : distort (R, p.distType, drive, crushHold, crushCount, distPrevR);

        // sub layer: clean, mono, after the drive
        if (p.subOn)
        {
            const float lph = (float) layerPh;
            const float sn = std::sin (kTwoPi * lph);
            const float tri = lph < 0.25f ? 4 * lph : (lph < 0.75f ? 2 - 4 * lph : 4 * lph - 4);
            const float sub = (sn * (1.0f - subShape) + tri * subShape) * subLevel;
            layerPh += inc * std::exp2 ((float) p.subOct); if (layerPh >= 1.0) layerPh -= 1.0;
            L += sub; R += sub;
        }
        const float e = amp.next() * velGain * (1.0f - p.duck * kickEnv) * (fading > 0 ? fadeGain : 1.0f);
        outL[i] += L * e * 0.6f; outR[i] += R * e * 0.6f;
        if (! amp.active() && ! kickActive) { active = false; return; }
    }
    if (t > delaySamples && ! amp.active() && ! kickActive) active = false;
}

// ================================================================== engine
void BassEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& v : voices) { v.prepare (sampleRate); v.kill(); }
    held.clear(); held.reserve (128); restart(); lfoPhase = 0;
    scratch.setSize (5 + numSm + 1, 4096);
    lib.prepare (sampleRate); libBuf.setSize (2, 4096); kickEnv.assign (4096, 0.0f); latePos = 0;
    lateL.assign ((size_t) (0.13 * sampleRate) + 8, 0.0f); lateR = lateL;
    gain.reset (sampleRate, 0.03); kickGain.reset (sampleRate, 0.03);
    for (auto& x : sm) x.reset (sampleRate, 0.03);
    smCutoff.reset (sampleRate, 0.03);
    smoothInit = false;
}

int BassEngine::activeVoiceCount() const { int c = 0; for (auto& v : voices) c += v.isActive() ? 1 : 0; return c; }
void BassEngine::mapLibrary()
{
    auto q = libPatch; const auto& p = params;
    q.on = params.on && params.lib; q.channel = 0;
    q.ampA = p.a; q.ampD = p.decay; q.ampS = p.s; q.ampR = p.r;
    q.dropAmt = p.drop; q.dropTime = p.dropTime; q.cutoff = p.cutoff; q.reso = p.reso; q.fltEnv = p.fltEnv;
    q.glide = p.glide; q.voiceMode = p.mono ? (p.glideAlways ? 1 : 2) : 0; q.bendRange = p.bendRange;
    q.oscAWave = p.shape; q.uniDetune = p.detune; q.uniWidth = p.width; q.fltDrive = p.distType == 0 ? p.drive : 0.0f;
    q.oscAOct += p.oct; q.oscBOct += p.oct;
    libNow = q; lib.setParams (q); lib.mod.bpm = p.bpm;
}

void BassEngine::allNotesOff() { lib.allNotesOff(); for (auto& v : voices) v.release(); held.clear(); sustainPedal = false; }

void BassEngine::handleMidi (const juce::MidiMessage& m)
{
    if (! gate.accept (m, params.channel)) return;
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        if (! params.on || n < params.keyLow || n > params.keyHigh) return;
        if (params.lib) lib.handleMidi (juce::MidiMessage::noteOn (1, n, m.getFloatVelocity()));
        held.erase (std::remove (held.begin(), held.end(), n), held.end()); held.push_back (n);
        if (params.mono)
        {
            auto& v = voices[0];
            for (int i = 1; i < maxVoices; ++i) voices[i].kill();
            if (v.isActive() && held.size() > 1 && v.held) v.glideTo (n);       // overlapping (gebunden): slide, no new kick
            else
            {
                float from = -1.0f;
                if (params.glideAlways && params.glide > 0 && lastPitch >= 0) from = v.isActive() ? v.currentPitch : lastPitch;
                v.start (n, m.getFloatVelocity(), from, params, ++seed * 2654435761u);
            }
            v.age = ++ageCounter;
        }
        else
        {
            BassVoice* v = nullptr;
            for (auto& x : voices) if (! x.isActive()) { v = &x; break; }
            if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
            v->start (n, m.getFloatVelocity(), (params.glideAlways && params.glide > 0 && lastPitch >= 0) ? lastPitch : -1.0f, params, ++seed * 2654435761u);
            v->age = ++ageCounter;
        }
        lastPitch = (float) n;
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        lib.handleMidi (juce::MidiMessage::noteOff (1, n));
        held.erase (std::remove (held.begin(), held.end(), n), held.end());
        if (params.mono)
        {
            auto& v = voices[0];
            if (! v.isActive() || v.note != n) return;
            if (! held.empty()) v.glideTo (held.back());
            else if (sustainPedal) { v.sustained = true; v.held = false; }
            else v.release();
            return;
        }
        for (auto& v : voices)
            if (v.isActive() && v.held && v.note == n) { if (sustainPedal) { v.sustained = true; v.held = false; } else v.release(); }
    }
    else if (m.isControllerOfType (1) || m.isChannelPressure()) lib.handleMidi (m);
    else if (m.isPitchWheel()) bend = (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isSustainPedalOn()) { sustainPedal = true; lib.handleMidi (m); }
    else if (m.isSustainPedalOff()) { lib.handleMidi (m); sustainPedal = false; for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); } }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
}

double BassEngine::wobbleHz() const { return params.lfoSync ? params.bpm / 60.0 / std::max (0.03125, divisionToBeats (params.lfoDiv)) : (double) params.lfoRate; }

void BassEngine::skip (int num) { lfoPhase += wobbleHz() * num / sr; lfoPhase -= std::floor (lfoPhase); }

void BassEngine::syncToSong (double ppq)
{
    if (! params.lfoSync) return;
    const double x = ppq / std::max (0.03125, divisionToBeats (params.lfoDiv));
    lfoPhase = x - std::floor (x);
}

void BassEngine::settle()
{
    lib.settle(); smoothInit = false; compEnv = 0; dcYL = dcYR = dcXL = dcXR = 0;
    gain.setCurrentAndTargetValue (params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f);
    kickGain.setCurrentAndTargetValue (params.on ? juce::Decibels::decibelsToGain (params.kickLevel, -48.0f) : 0.0f);
}

void BassEngine::render (juce::AudioBuffer<float>& buffer, int start, int num, juce::AudioBuffer<float>* kickOut)
{
    gain.setTargetValue (params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f);
    kickGain.setTargetValue (params.on ? juce::Decibels::decibelsToGain (params.kickLevel, -48.0f) : 0.0f);
    constexpr int modBase = 5;
    if (scratch.getNumSamples() < num || scratch.getNumChannels() < modBase + numSm + 1) scratch.setSize (modBase + numSm + 1, num, false, false, true);
    for (int c = 0; c < 4; ++c) scratch.clear (c, 0, num);
    // smoothed controls
    {
        const float targets[numSm] = { params.shape, params.drive, params.subShape, params.subLevel, params.smpLevel, params.move, params.width, params.detune, params.comp };
        const float cut = juce::jlimit (20.0f, 20000.0f, params.cutoff);
        if (! smoothInit) { for (int k = 0; k < numSm; ++k) sm[k].setCurrentAndTargetValue (targets[k]); smCutoff.setCurrentAndTargetValue (cut); smoothInit = true; }
        for (int k = 0; k < numSm; ++k)
        {
            sm[k].setTargetValue (targets[k]);
            auto* d = scratch.getWritePointer (modBase + k);
            if (sm[k].isSmoothing()) for (int i = 0; i < num; ++i) d[i] = sm[k].getNextValue();
            else std::fill (d, d + num, targets[k]);
        }
        smCutoff.setTargetValue (cut);
        auto* d = scratch.getWritePointer (modBase + numSm);
        if (smCutoff.isSmoothing()) for (int i = 0; i < num; ++i) d[i] = smCutoff.getNextValue();
        else std::fill (d, d + num, cut);
    }
    BassMod mod;
    mod.lfo = params.lfoAmt > 0 ? scratch.getReadPointer (4) : nullptr;
    mod.shape = scratch.getReadPointer (modBase + smShape);       mod.drive = scratch.getReadPointer (modBase + smDrive);
    mod.subShape = scratch.getReadPointer (modBase + smSubShape); mod.subLevel = scratch.getReadPointer (modBase + smSubLevel);
    mod.smpLevel = scratch.getReadPointer (modBase + smSmpLevel); mod.move = scratch.getReadPointer (modBase + smMove);
    mod.width = scratch.getReadPointer (modBase + smWidth);       mod.detune = scratch.getReadPointer (modBase + smDetune);
    mod.cutoff = scratch.getReadPointer (modBase + numSm);
    // wobble LFO (free running, tempo-synced); runs even when silent so the groove stays locked
    {
        auto* lf = scratch.getWritePointer (4);
        const double hz = wobbleHz();
        if (params.lfoAmt <= 0) skip (num);
        else for (int i = 0; i < num; ++i)
        {
            const float ph = (float) lfoPhase;
            float v;
            switch (params.lfoShape)
            {
                case 1:  v = 1.0f - 4.0f * std::abs (ph - 0.5f); break;
                case 2:  v = 1.0f - 2.0f * ph; break;
                case 3:  v = ph < 0.5f ? 1.0f : -1.0f; break;
                default: v = std::sin (kTwoPi * ph); break;
            }
            lf[i] = 0.5f * (v - 1.0f);                // 0 .. -1: the wobble closes the filter from the cutoff down
            lfoPhase += hz / sr; if (lfoPhase >= 1.0) lfoPhase -= std::floor (lfoPhase);
        }
    }
    bool any = false;
    const bool late = ! lib.isIdle() || lateTail > 0;
    if ((int) kickEnv.size() < num) kickEnv.resize ((size_t) num);
    if (late) { std::fill (kickEnv.begin(), kickEnv.begin() + num, 0.0f); mod.kickEnv = kickEnv.data(); }
    for (auto& v : voices)
        if (v.isActive())
        {
            v.render (scratch.getWritePointer (0), scratch.getWritePointer (1), num, params, kickSample.get(),
                      scratch.getWritePointer (2), scratch.getWritePointer (3), bend * params.bendRange,
                      bassSample.get(), &mod);
            any = true;
        }
    if (late)
    {
        any = true;
        if (libBuf.getNumSamples() < num) libBuf.setSize (2, num, false, false, true);
        libBuf.clear (0, num); lib.mod.bend = bend;
        if (params.lfoAmt > 0)
            for (int at = 0; at < num; at += 32)
            {
                auto q = libNow; q.cutoff = juce::jlimit (20.0f, 20000.0f, q.cutoff * std::exp2 (mod.lfo[at] * params.lfoAmt * 4.0f));
                lib.setParams (q); lib.render (libBuf, at, std::min (32, num - at));
            }
        else { lib.setParams (libNow); lib.render (libBuf, 0, num); }
        // starts later than the kick if wanted, makes room for it, and may be driven harder than the patch itself
        const int size = (int) lateL.size(), wait = juce::jlimit (0, size - 1, params.kickOn ? (int) (params.offsetMs * 0.001 * sr) : 0);
        if (lib.isIdle()) lateTail = std::max (0, lateTail - num); else lateTail = wait;
        auto* bl = scratch.getWritePointer (0); auto* br = scratch.getWritePointer (1);
        const auto* dr = mod.drive;
        for (int i = 0; i < num; ++i)
        {
            float x = libBuf.getSample (0, i), y = libBuf.getSample (1, i);
            if (params.distType > 0) { x = distort (x * 2.0f, params.distType, dr[i], libHold[0], libCount[0], libPrev[0]) * 0.5f; y = distort (y * 2.0f, params.distType, dr[i], libHold[1], libCount[1], libPrev[1]) * 0.5f; }
            if (wait > 0) { auto& a = lateL[(size_t) latePos]; auto& b = lateR[(size_t) latePos]; a = x; b = y; const int rp = (latePos + size - wait) % size; x = lateL[(size_t) rp]; y = lateR[(size_t) rp]; latePos = (latePos + 1) % size; }
            const float g = 2.0f * (1.0f - params.duck * kickEnv[(size_t) i]);
            bl[i] += x * g; br[i] += y * g;
        }
    }
    if (! any && std::abs (dcYL) + std::abs (dcYR) < 1.0e-6f) { compEnv = 0; dcYL = dcYR = dcXL = dcXR = 0; return; }
    // bus: mono low end + glue compressor ("Druck")
    {
        auto* bl = scratch.getWritePointer (0); auto* br = scratch.getWritePointer (1);
        if (params.monoLo > 1.0f)
        {
            const float a = 1.0f - std::exp (-kTwoPi * params.monoLo / (float) sr);
            for (int i = 0; i < num; ++i)
            {
                monoLpL += a * (bl[i] - monoLpL); monoLpL2 += a * (monoLpL - monoLpL2);
                monoLpR += a * (br[i] - monoLpR); monoLpR2 += a * (monoLpR - monoLpR2);
                const float mono = 0.5f * (monoLpL2 + monoLpR2);
                bl[i] += mono - monoLpL2; br[i] += mono - monoLpR2;
            }
        }
        const float* compAmt = scratch.getReadPointer (modBase + smComp);
        if (params.comp > 0.001f || compAmt[0] > 0.001f)
        {
            const float att = std::exp (-1.0f / (0.004f * (float) sr)), rel = std::exp (-1.0f / (0.12f * (float) sr));
            float thr = 1, ratio = 1, makeup = 1, last = -1;
            for (int i = 0; i < num; ++i)
            {
                if (compAmt[i] != last)
                {
                    last = compAmt[i];
                    thr = juce::Decibels::decibelsToGain (-6.0f - last * 24.0f);
                    ratio = 1.0f + last * 7.0f;
                    makeup = std::pow (1.0f / thr, (1.0f - 1.0f / ratio) * 0.6f);
                }
                const float x = std::max (std::abs (bl[i]), std::abs (br[i]));
                compEnv = x > compEnv ? att * compEnv + (1 - att) * x : rel * compEnv + (1 - rel) * x;
                float gr = 1.0f;
                if (compEnv > thr) gr = std::pow (compEnv / thr, 1.0f / ratio - 1.0f);
                bl[i] *= gr * makeup; br[i] *= gr * makeup;
            }
        }
    }
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : l;
    auto* kl = kickOut != nullptr ? kickOut->getWritePointer (0, start) : l;
    auto* kr = kickOut != nullptr ? kickOut->getWritePointer (1, start) : r;
    const float dcR = 1.0f - kTwoPi * 5.0f / (float) sr;    // 5 Hz DC blocker on the bass body (asymmetric drive, detuned saws)
    for (int i = 0; i < num; ++i)
    {
        const float g = gain.getNextValue(), kg = kickGain.getNextValue();
        const float xl = scratch.getSample (0, i), xr = scratch.getSample (1, i);
        dcYL = xl - dcXL + dcR * dcYL; dcXL = xl;
        dcYR = xr - dcXR + dcR * dcYR; dcXR = xr;
        l[i] += dcYL * g; r[i] += dcYR * g;
        kl[i] += scratch.getSample (2, i) * kg; kr[i] += scratch.getSample (3, i) * kg;
    }
}

void BassEngine::renderNote (const BassParams& p, int note, int hold, int total, double sampleRate, float* l, float* r, const SampleData* bassSample)
{
    BassVoice v; v.prepare (sampleRate);
    v.start (note, 0.9f, -1.0f, p, 99);
    std::fill (l, l + total, 0.0f); std::fill (r, r + total, 0.0f);
    std::vector<float> kl ((size_t) total, 0.0f), kr ((size_t) total, 0.0f);
    int pos = 0;
    while (pos < total && v.isActive())
    {
        int n = std::min (256, total - pos);
        if (pos < hold) n = std::min (n, hold - pos);
        v.render (l + pos, r + pos, n, p, nullptr, kl.data() + pos, kr.data() + pos, 0.0f, bassSample);
        pos += n;
        if (pos == hold) v.release();
    }
    for (int i = 0; i < total; ++i) { l[i] += kl[(size_t) i]; r[i] += kr[(size_t) i]; }
}
} // namespace ef
