#include "SamplerEngine.h"
#include "DrumKit.h"


namespace ef
{
// ---------------------------------------------------------------- band-limited copies
namespace
{
struct MipKernel
{
    // windowed sinc for a rate change of 1/sqrt(2): cut-off at 90 % of the new Nyquist, 32 taps, Kaiser window
    static constexpr int half = 16, res = 256;
    std::vector<float> h;
    MipKernel()
    {
        const double fc = 0.45 / std::sqrt (2.0);            // cycles per input sample
        auto i0 = [] (double v) { double sum = 1, t = 1; for (int k = 1; k < 25; ++k) { t *= (v / (2 * k)) * (v / (2 * k)); sum += t; } return sum; };
        h.resize ((size_t) (2 * half * res + 2));
        for (size_t i = 0; i < h.size(); ++i)
        {
            const double x = (double) i / res - half;
            const double r = x / half;
            const double sinc = std::abs (x) < 1e-9 ? 2 * fc : std::sin (2 * juce::MathConstants<double>::pi * fc * x) / (juce::MathConstants<double>::pi * x);
            h[i] = std::abs (r) >= 1.0 ? 0.0f : (float) (sinc * i0 (8.0 * std::sqrt (1 - r * r)) / i0 (8.0));
        }
    }
    inline float at (double x) const   // x in input samples from the output position
    {
        const double u = (x + half) * res;
        if (u < 0 || u >= (double) (h.size() - 1)) return 0.0f;
        const int i = (int) u; const float f = (float) (u - i);
        return h[(size_t) i] + (h[(size_t) i + 1] - h[(size_t) i]) * f;
    }
};
}

void SampleData::buildMips (const std::function<bool()>& shouldStop)
{
    if (mipsReady.load()) return;
    mips.clear();
    const int len = audio.getNumSamples();
    if (len < 64 || len > (int) (sampleRate * 60.0)) return;   // very long recordings are rarely transposed far: spare the memory
    static const MipKernel kernel;
    const double step = std::sqrt (2.0);
    mips.reserve ((size_t) maxMips);                            // src below points into it: no reallocation
    const juce::AudioBuffer<float>* src = &audio;
    for (int level = 1; level <= maxMips; ++level)
    {
        if (shouldStop && shouldStop()) { mips.clear(); return; }
        const int inLen = src->getNumSamples();
        const int outLen = (int) std::floor ((inLen - 1) / step) + 1;
        if (outLen < 16) break;
        juce::AudioBuffer<float> dst (2, outLen);
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* in = src->getReadPointer (ch);
            float* out = dst.getWritePointer (ch);
            for (int j = 0; j < outLen; ++j)
            {
                const double x = j * step;
                const int c = (int) std::floor (x);
                double acc = 0;
                for (int i = c - MipKernel::half + 1; i <= c + MipKernel::half; ++i)
                    if (i >= 0 && i < inLen) acc += in[i] * kernel.at (x - i);
                out[j] = (float) acc;
            }
        }
        mips.push_back (std::move (dst));
        src = &mips.back();
    }
    mipsReady.store (true, std::memory_order_release);
}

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
    note = n; velocity = vel; held = true; sustained = false; finished = false; fadeOut = 1; fading = 0; fadeGain = 1;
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
        g.mip = s.mipFor (std::abs (g.inc));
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
    // faster than recorded: read the band-limited copy for this speed (positions stay in original samples)
    const int mip = s.mipFor (inc);
    const double mSc = SampleData::mipScale (mip);
    const float* mL = s.mipData (mip, 0); const float* mR = s.mipData (mip, 1); const int mLen = s.mipLength (mip);

    for (int i = 0; i < n; ++i)
    {
        float L = 0, R = 0;
        if (! gran)
        {
            if (! finished)
            {
                L = hermite (mL, mLen, pos * mSc); R = hermite (mR, mLen, pos * mSc);
                if (p.loop && xf > 1)
                {
                    if (! p.reverse && pos > lb - xf)
                    {
                        const float w = (float) ((pos - (lb - xf)) / xf);
                        L = L * (1 - w) + hermite (mL, mLen, (pos - loopLen) * mSc) * w;
                        R = R * (1 - w) + hermite (mR, mLen, (pos - loopLen) * mSc) * w;
                    }
                    else if (p.reverse && pos < la + xf)
                    {
                        const float w = (float) (((la + xf) - pos) / xf);
                        L = L * (1 - w) + hermite (mL, mLen, (pos + loopLen) * mSc) * w;
                        R = R * (1 - w) + hermite (mR, mLen, (pos + loopLen) * mSc) * w;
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
                const double gs = SampleData::mipScale (g.mip);
                L += hermite (s.mipData (g.mip, 0), s.mipLength (g.mip), g.pos * gs) * win * g.panL;
                R += hermite (s.mipData (g.mip, 1), s.mipLength (g.mip), g.pos * gs) * win * g.panR;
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

        float e = amp.next() * velGain;
        if (fading > 0) { fadeGain *= fading; e *= fadeGain; if (fadeGain < 1.0e-4f) amp.reset(); }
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
SamplerEngine::SamplerEngine() : kit (std::make_unique<DrumEngine>()) {}
SamplerEngine::~SamplerEngine() = default;
bool SamplerEngine::isIdle() const { for (auto& v : voices) if (v.isActive()) return false; return kit->isIdle(); }
void SamplerEngine::killAll() { allNotesOff(); for (auto& v : voices) v.kill(); kit->killAll(); }
void SamplerEngine::fadeAll (float ms) { sustainPedal = false; for (auto& v : voices) if (v.isActive()) v.quickFade (ms); kit->fadeAll (ms); }

void SamplerEngine::prepare (double sampleRate)
{
    kit->prepare (sampleRate);
    sr = sampleRate;
    for (auto& v : voices) { v.prepare (sampleRate); v.kill(); }
    scratch.setSize (2, 4096); restart();
    gainL.reset (sampleRate, 0.03); gainR.reset (sampleRate, 0.03);
}

void SamplerEngine::setSample (SampleData::Ptr s)
{
    for (auto& v : voices) v.kill();
    sample = std::move (s);
}

void SamplerEngine::allNotesOff() { kit->releaseAll(); for (auto& v : voices) v.release(); sustainPedal = false; }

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
        if (params.kit) { if (params.on) kit->noteOn (note, m.getFloatVelocity()); return; }
        if (! params.on || sample == nullptr || note < params.keyLow || note > params.keyHigh) return;
        SamplerVoice* v = nullptr;
        for (auto& x : voices) if (! x.isActive()) { v = &x; break; }
        if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
        v->start (note, m.getFloatVelocity(), params, *sample, ++seed * 747796405u);
        v->age = ++ageCounter;
    }
    else if (m.isNoteOff())
    {
        kit->noteOff (m.getNoteNumber());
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

void SamplerEngine::targetGains (float& l, float& r) const
{
    const float g = params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f;
    const float pan = (params.pan + 1.0f) * 0.5f;
    l = g * std::cos (pan * 1.5707963f) * 1.4142f; r = g * std::sin (pan * 1.5707963f) * 1.4142f;
}

void SamplerEngine::settle() { float l, r; targetGains (l, r); gainL.setCurrentAndTargetValue (l); gainR.setCurrentAndTargetValue (r); }

void SamplerEngine::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    { float l, r; targetGains (l, r); gainL.setTargetValue (l); gainR.setTargetValue (r); }
    const bool drums = ! kit->isIdle();
    if (sample == nullptr && ! drums) return;
    if (scratch.getNumSamples() < num) scratch.setSize (2, num, false, false, true);
    scratch.clear (0, num);
    bool any = drums;
    if (drums) kit->render (scratch.getWritePointer (0), scratch.getWritePointer (1), num);
    if (sample != nullptr) for (auto& v : voices)
        if (v.isActive()) { v.render (scratch.getWritePointer (0), scratch.getWritePointer (1), num, params, *sample); any = true; }
    if (! any) return;
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : l;
    auto* sl = scratch.getReadPointer (0); auto* sr2 = scratch.getReadPointer (1);
    for (int i = 0; i < num; ++i) { l[i] += sl[i] * gainL.getNextValue(); r[i] += sr2[i] * gainR.getNextValue(); }
}
} // namespace ef
