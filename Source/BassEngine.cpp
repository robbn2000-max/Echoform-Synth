#include "BassEngine.h"

namespace ef
{
void BassVoice::start (int n, float vel, float fromPitch, const BassParams& p, uint32_t seed)
{
    note = n; velocity = vel; held = true; sustained = false;
    targetPitch = (float) n; currentPitch = fromPitch < 0 ? (float) n : fromPitch;
    if (! active) { for (auto& x : ph) x = 0; subPh = 0; fl.reset(); fr.reset(); rng.seed (seed); }
    // randomise reese phases a little for a fresh beat pattern per note
    for (int i = 0; i < 4; ++i) ph[i] = rng.next01();
    t = 0; kickT = 0; kickPh = 0; kickPos = 0;
    kickActive = p.kickOn;
    delaySamples = (int) (p.offsetMs * 0.001 * sr);
    amp.reset();           // amp starts after the offset
    active = true;
}

static inline float distort (float x, int type, float drive, float& hold, int& count)
{
    if (drive <= 0.001f) return x;
    switch (type)
    {
        case 0: { const float g = 1.0f + drive * 9.0f; return fastTanh (x * g) / fastTanh (std::min (g, 3.0f)); }
        case 1: { const float g = 1.0f + drive * 14.0f; return std::clamp (x * g, -1.0f, 1.0f) * 0.85f; }
        case 2:
        {
            float y = x * (1.0f + drive * 6.0f);
            for (int k = 0; k < 4 && std::abs (y) > 1.0f; ++k) y = y > 1.0f ? 2.0f - y : -2.0f - y;
            return y * 0.9f;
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

void BassVoice::render (float* outL, float* outR, int n, const BassParams& p, const SampleData* ks, float* kickL, float* kickR, float bendSemis)
{
    if (! active) return;
    const float fsr = (float) sr;
    amp.set (p.a, p.decay, p.s, p.r, fsr);
    const float glideCoef = p.glide <= 0.0005f ? 0.0f : std::exp (-1.0f / (p.glide * 0.25f * fsr));
    const float velGain = 0.5f + 0.5f * velocity;
    const float dropTau = std::max (0.002f, p.dropTime) * fsr;
    const float kickTau = std::max (0.02f, p.kickDecay) * fsr / 6.9f;
    const float fenvTau = std::max (0.02f, p.decay * 0.4f) * fsr;
    const float det = p.detune * p.detune * 0.6f; // semitones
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
                const float a = hermite (ks->audio.getReadPointer (0), len, kickPos);
                const float b = hermite (ks->audio.getReadPointer (1), len, kickPos);
                kick = 0.5f * (a + b);
                kickPos += kickTuneRatio * ks->sampleRate / sr;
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

        // ---------------- bass body
        if (t == delaySamples) amp.noteOn();
        if (t < delaySamples) continue;
        const int bt = t - delaySamples;

        currentPitch = glideCoef > 0 ? targetPitch + (currentPitch - targetPitch) * glideCoef : targetPitch;
        float pitch = currentPitch + p.oct * 12.0f + bendSemis;
        if (p.mode == 1) pitch += p.drop * std::exp (-(float) bt / dropTau);
        const float f0 = std::min (midiToHz (pitch), fsr * 0.45f);
        const float inc = f0 / fsr;

        float L = 0, R = 0;
        if (p.mode <= 1)
        {
            const float sn = std::sin (kTwoPi * (float) subPh);
            float x;
            if (p.shape < 0.5f)
            {
                const float tph = (float) subPh;
                const float tri = tph < 0.25f ? 4 * tph : (tph < 0.75f ? 2 - 4 * tph : 4 * tph - 4);
                const float m = p.shape * 2.0f;
                x = sn * (1 - m) + tri * m;
            }
            else
            {
                const float g = 1.0f + (p.shape - 0.5f) * 16.0f;
                x = fastTanh (sn * g) / fastTanh (g);
            }
            subPh += inc; if (subPh >= 1.0) subPh -= 1.0;
            L = R = x;
        }
        else
        {
            movePh += (0.05f + p.move * 1.5f) / fsr; if (movePh >= 1.0f) movePh -= 1.0f;
            const float wob = 1.0f + 0.5f * p.move * std::sin (kTwoPi * movePh);
            static const float offs[4] = { -1.0f, -0.33f, 0.33f, 1.0f };
            for (int k = 0; k < 4; ++k)
            {
                const float ik = inc * std::exp2 (offs[k] * det * wob / 12.0f);
                const float tp = (float) ph[k];
                const float saw = 2.0f * tp - 1.0f - polyBlep (tp, ik);
                ph[k] += ik; if (ph[k] >= 1.0) ph[k] -= 1.0;
                const float pan = 0.5f + (k % 2 == 0 ? -0.5f : 0.5f) * p.width;
                L += saw * (1.0f - pan) * 0.5f; R += saw * pan * 0.5f;
            }
            const float sub = std::sin (kTwoPi * (float) subPh) * (0.3f + 0.7f * p.shape);
            subPh += inc * 0.5f; if (subPh >= 1.0) subPh -= 1.0;
            L += sub; R += sub;
        }

        if ((bt & 15) == 0)
        {
            const float fenv = std::exp (-(float) bt / fenvTau);
            const float fc = p.cutoff * std::exp2 (p.fltEnv * 5.0f * fenv);
            fl.set (fc, p.reso, fsr); fr.set (fc, p.reso, fsr);
        }
        float lp, bp, hp;
        fl.process (L, lp, bp, hp); L = lp;
        fr.process (R, lp, bp, hp); R = lp;
        L = distort (L, p.distType, p.drive, crushHold, crushCount);
        R = p.distType == 3 ? L : distort (R, p.distType, p.drive, crushHold, crushCount);

        const float e = amp.next() * velGain * (1.0f - p.duck * kickEnv);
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
    held.clear(); held.reserve (128);
    scratch.setSize (4, 4096);
    gain.reset (sampleRate, 0.03); kickGain.reset (sampleRate, 0.03);
}

int BassEngine::activeVoiceCount() const { int c = 0; for (auto& v : voices) c += v.isActive() ? 1 : 0; return c; }
void BassEngine::allNotesOff() { for (auto& v : voices) v.release(); held.clear(); sustainPedal = false; }

void BassEngine::handleMidi (const juce::MidiMessage& m)
{
    if (params.channel > 0 && m.getChannel() != params.channel) return;
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        if (! params.on || n < params.keyLow || n > params.keyHigh) return;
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
    else if (m.isPitchWheel()) bend = (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isSustainPedalOn()) sustainPedal = true;
    else if (m.isSustainPedalOff()) { sustainPedal = false; for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); } }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
}

void BassEngine::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    gain.setTargetValue (params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f);
    kickGain.setTargetValue (params.on ? juce::Decibels::decibelsToGain (params.kickLevel, -48.0f) : 0.0f);
    if (scratch.getNumSamples() < num) scratch.setSize (4, num, false, false, true);
    scratch.clear (0, num);
    bool any = false;
    for (auto& v : voices)
        if (v.isActive())
        {
            v.render (scratch.getWritePointer (0), scratch.getWritePointer (1), num, params, kickSample.get(),
                      scratch.getWritePointer (2), scratch.getWritePointer (3), bend * params.bendRange);
            any = true;
        }
    if (! any) return;
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : l;
    for (int i = 0; i < num; ++i)
    {
        const float g = gain.getNextValue(), kg = kickGain.getNextValue();
        l[i] += scratch.getSample (0, i) * g + scratch.getSample (2, i) * kg;
        r[i] += scratch.getSample (1, i) * g + scratch.getSample (3, i) * kg;
    }
}

void BassEngine::renderNote (const BassParams& p, int note, int hold, int total, double sampleRate, float* l, float* r)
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
        v.render (l + pos, r + pos, n, p, nullptr, kl.data() + pos, kr.data() + pos);
        pos += n;
        if (pos == hold) v.release();
    }
    for (int i = 0; i < total; ++i) { l[i] += kl[(size_t) i]; r[i] += kr[(size_t) i]; }
}
} // namespace ef
