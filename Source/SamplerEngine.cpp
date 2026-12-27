#include "SamplerEngine.h"

namespace ef
{
void SamplerVoice::prepare (double sampleRate) { sr = sampleRate; }

static void regionFor (const SamplerParams& p, int len, int& s0, int& s1, int& l0, int& l1)
{
    s0 = juce::jlimit (0, len - 1, (int) (std::min (p.start, p.end) * len));
    s1 = juce::jlimit (0, len,     (int) (std::max (p.start, p.end) * len));
    if (s1 - s0 < 64) s1 = std::min (len, s0 + 64);
    l0 = juce::jlimit (s0, s1, (int) (std::min (p.loopStart, p.loopEnd) * len));
    l1 = juce::jlimit (s0, s1, (int) (std::max (p.loopStart, p.loopEnd) * len));
    if (l1 - l0 < 32) { l0 = s0; l1 = s1; }
}

void SamplerVoice::start (int n, float vel, const SamplerParams& p, const SampleData& s, uint32_t seed)
{
    note = n; velocity = vel; held = true; sustained = false; finished = false; fadeOut = 1;
    rng.seed (seed);
    const int len = s.audio.getNumSamples();
    int s0, s1, l0, l1; regionFor (p, len, s0, s1, l0, l1);
    pos = p.reverse ? (double) s1 - 1 : (double) s0;
    scanOffset = 0; untilNextGrain = 0; holdCounter = 0; crushSm = -1.0f;
    loopA = l0; loopB = l1; loopLatched = true;
    for (auto& g : grains) g.on = false;
    fl.reset(); fr.reset();
    amp.noteOn();
    active = true;
}

void SamplerVoice::spawnGrain (const SamplerParams& p, const SampleData& s, double ratio, int s0, int s1)
{
    for (auto& g : grains)
    {
        if (g.on) continue;
        const double region = (double) (s1 - s0);
        double centre = s0 + p.position * region + scanOffset;
        centre = s0 + std::fmod (std::fmod (centre - s0, region) + region, region);
        centre += rng.nextBi() * p.spray * region * 0.25;
        g.pos = juce::jlimit ((double) s0, (double) s1 - 1, centre);
        const double rnd = std::exp2 (rng.nextBi() * p.grainPitch / 12.0);
        g.inc = ratio * rnd * (s.sampleRate / sr) * (p.reverse ? -1.0 : 1.0);
        g.len = std::max (16, (int) (p.grainSize * 0.001 * sr));
        g.age = 0;
        const float pan = 0.5f + rng.nextBi() * 0.5f * p.grainWidth;
        g.panL = std::cos (pan * 1.5707963f) * 1.4142f;
        g.panR = std::sin (pan * 1.5707963f) * 1.4142f;
        g.on = true;
        return;
    }
}

void SamplerVoice::render (float* outL, float* outR, int n, const SamplerParams& p, const SampleData& s)
{
    if (! active) return;
    const float fsr = (float) sr;
    amp.set (p.ampA, p.ampD, p.ampS, p.ampR, fsr);
    const int len = s.audio.getNumSamples();
    if (len < 64) { kill(); return; }
    const float* dL = s.audio.getReadPointer (0);
    const float* dR = s.audio.getReadPointer (1);
    int s0, s1, l0, l1; regionFor (p, len, s0, s1, l0, l1);

    const float semis = (p.keytrack ? (float) (note - p.root) : 0.0f) + p.tune + p.fine * 0.01f;
    const double ratio = std::exp2 (semis / 12.0);
    const double inc = ratio * s.sampleRate / sr;
    const float velGain = 1.0f - p.velSens + p.velSens * velocity;

    fl.set (p.cutoff, p.reso, fsr); fr.set (p.cutoff, p.reso, fsr);
    const bool useFilter = ! (p.fltMode == 0 && p.cutoff > 19000.0f);
    const int holdLen = 1 + (int) (p.downsample * p.downsample * 40.0f);
    if (crushSm < 0.0f) crushSm = p.crush;
    const float crushCoef = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));   // 20 ms glide: no steps when Bits is automated
    const float driveGain = 1.0f + p.drive * 12.0f;
    const float driveNorm = 1.0f / fastTanh (driveGain);

    const bool gran = p.mode == 1;
    if (! loopLatched) { loopA = l0; loopB = l1; loopLatched = true; }
    // the region currently playing; switches to (l0, l1) at the loop seam
    double la = loopA, lb = loopB;
    double loopLen = lb - la;
    double xf = std::min (0.01 * s.sampleRate, loopLen * 0.25);
    auto adoptNewLoop = [&]
    {
        loopA = l0; loopB = l1; la = l0; lb = l1;
        loopLen = lb - la; xf = std::min (0.01 * s.sampleRate, loopLen * 0.25);
    };
    const float grainNorm = 1.0f / std::sqrt (std::max (1.0f, p.density * p.grainSize * 0.001f));

    for (int i = 0; i < n; ++i)
    {
        float L = 0, R = 0;
        if (! gran)
        {
            if (! finished)
            {
                L = hermite (dL, len, pos); R = hermite (dR, len, pos);
                if (p.loop && xf > 1)
                {
                    if (! p.reverse && pos > lb - xf)
                    {
                        const float w = (float) ((pos - (lb - xf)) / xf);
                        L = L * (1 - w) + hermite (dL, len, pos - loopLen) * w;
                        R = R * (1 - w) + hermite (dR, len, pos - loopLen) * w;
                    }
                    else if (p.reverse && pos < la + xf)
                    {
                        const float w = (float) (((la + xf) - pos) / xf);
                        L = L * (1 - w) + hermite (dL, len, pos + loopLen) * w;
                        R = R * (1 - w) + hermite (dR, len, pos + loopLen) * w;
                    }
                }
                pos += p.reverse ? -inc : inc;
                if (p.loop)
                {
                    if (! p.reverse && pos >= lb)
                    {
                        // the crossfade has already blended into la; continue there, then take the new points
                        pos = la + (pos - lb);
                        if (la != l0 || lb != l1) { adoptNewLoop(); if (pos < la || pos >= lb - xf) pos = la; }
                    }
                    else if (p.reverse && pos < la)
                    {
                        pos = lb - (la - pos);
                        if (la != l0 || lb != l1) { adoptNewLoop(); if (pos >= lb || pos < la + xf) pos = lb - 1; }
                    }
                }
                else if ((! p.reverse && pos >= s1) || (p.reverse && pos < s0)) finished = true;
                // short declick fade near region boundary
                if (! p.loop)
                {
                    const double remain = p.reverse ? pos - s0 : s1 - pos;
                    if (remain < 64) { const float g = (float) std::max (0.0, remain / 64.0); L *= g; R *= g; }
                }
            }
        }
        else
        {
            if (--untilNextGrain <= 0)
            {
                spawnGrain (p, s, ratio, s0, s1);
                const float jitter = 1.0f + rng.nextBi() * 0.25f;
                untilNextGrain = std::max (1, (int) (sr / std::max (0.5f, p.density) * jitter));
            }
            scanOffset += p.scan * s.sampleRate / sr;
            for (auto& g : grains)
            {
                if (! g.on) continue;
                const float ph = (float) g.age / (float) g.len;
                const float w = std::sin (3.14159265f * ph);
                const float win = w * w;
                L += hermite (dL, len, g.pos) * win * g.panL;
                R += hermite (dR, len, g.pos) * win * g.panR;
                g.pos += g.inc;
                if (g.pos >= s1) g.pos -= (s1 - s0);
                if (g.pos < s0)  g.pos += (s1 - s0);
                if (++g.age >= g.len) g.on = false;
            }
            L *= grainNorm; R *= grainNorm;
        }

        // ---- mangling
        if (holdLen > 1)
        {
            if (holdCounter-- <= 0) { holdCounter = holdLen - 1; holdL = L; holdR = R; }
            L = holdL; R = holdR;
        }
        crushSm += (p.crush - crushSm) * crushCoef;
        if (crushSm > 0.001f)
        {
            const float q = std::exp2 (15.0f - crushSm * 14.0f);
            L = std::round (L * q) / q; R = std::round (R * q) / q;
        }
        if (p.drive > 0.0005f)
        {
            const float wet = std::min (1.0f, p.drive / 0.05f);   // fade in so the first notch of drive does not jump
            L += (fastTanh (L * driveGain) * driveNorm - L) * wet; R += (fastTanh (R * driveGain) * driveNorm - R) * wet;
        }
        if (useFilter)
        {
            float lp, bp, hp;
            fl.process (L, lp, bp, hp); L = p.fltMode == 0 ? lp : (p.fltMode == 1 ? bp : hp);
            fr.process (R, lp, bp, hp); R = p.fltMode == 0 ? lp : (p.fltMode == 1 ? bp : hp);
        }

        const float e = amp.next() * velGain;
        outL[i] += L * e; outR[i] += R * e;
        if (! amp.active() || (finished && ! gran)) { active = false; displayPos = -1.0f; return; }
    }
    if (gran)
    {
        const double region = (double) (s1 - s0);
        double c = s0 + p.position * region + scanOffset;
        c = s0 + std::fmod (std::fmod (c - s0, region) + region, region);
        displayPos = (float) (c / len);
    }
    else displayPos = (float) (pos / len);
}

// ============================================================ engine
void SamplerEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& v : voices) { v.prepare (sampleRate); v.kill(); }
    scratch.setSize (2, 4096);
    gainL.reset (sampleRate, 0.03); gainR.reset (sampleRate, 0.03);
}

void SamplerEngine::setSample (SampleData::Ptr s)
{
    for (auto& v : voices) v.kill();
    sample = std::move (s);
}

void SamplerEngine::allNotesOff() { for (auto& v : voices) v.release(); sustainPedal = false; }

void SamplerEngine::getPlayPositions (juce::Array<float>& out) const
{
    out.clearQuick();
    for (auto& v : voices) if (v.isActive()) { auto p = v.displayPosition(); if (p >= 0) out.add (p); }
}

void SamplerEngine::handleMidi (const juce::MidiMessage& m)
{
    if (! gate.accept (m, params.channel)) return;
    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        if (! params.on || sample == nullptr || note < params.keyLow || note > params.keyHigh) return;
        SamplerVoice* v = nullptr;
        for (auto& x : voices) if (! x.isActive()) { v = &x; break; }
        if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
        v->start (note, m.getFloatVelocity(), params, *sample, ++seed * 747796405u);
        v->age = ++ageCounter;
    }
    else if (m.isNoteOff())
    {
        for (auto& v : voices)
            if (v.isActive() && v.held && v.note == m.getNoteNumber())
            {
                if (sustainPedal) { v.sustained = true; v.held = false; } else v.release();
            }
    }
    else if (m.isSustainPedalOn()) sustainPedal = true;
    else if (m.isSustainPedalOff())
    {
        sustainPedal = false;
        for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) allNotesOff();
}

void SamplerEngine::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    const float g = params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f;
    const float pan = (params.pan + 1.0f) * 0.5f;
    gainL.setTargetValue (g * std::cos (pan * 1.5707963f) * 1.4142f);
    gainR.setTargetValue (g * std::sin (pan * 1.5707963f) * 1.4142f);
    if (sample == nullptr) return;
    if (scratch.getNumSamples() < num) scratch.setSize (2, num, false, false, true);
    scratch.clear (0, num);
    bool any = false;
    for (auto& v : voices)
        if (v.isActive()) { v.render (scratch.getWritePointer (0), scratch.getWritePointer (1), num, params, *sample); any = true; }
    if (! any) return;
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : l;
    auto* sl = scratch.getReadPointer (0); auto* sr2 = scratch.getReadPointer (1);
    for (int i = 0; i < num; ++i) { l[i] += sl[i] * gainL.getNextValue(); r[i] += sr2[i] * gainR.getNextValue(); }
}
} // namespace ef
