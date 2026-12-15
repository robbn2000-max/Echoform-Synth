#include "Effects.h"
#include "DspCommon.h"

namespace ef
{
void FxChain::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, blockSize), 2 };
    chorus.prepare (spec);
    reverb.prepare (spec);
    delayBuf.setSize (2, (int) (sampleRate * 4.5) + 8);
    wet.setSize (2, juce::jmax (1, blockSize));
    delaySamples.reset (sampleRate, 0.25);
    master.reset (sampleRate, 0.03);
    widthSm.reset (sampleRate, 0.05);
    const float ms[3] = { 4.7f, 8.3f, 12.9f };
    for (int i = 0; i < 3; ++i) ap[i].buf.assign ((size_t) std::max (1, (int) (ms[i] * 0.001 * sampleRate)), 0.0f);
    sideHp.set (150.0f, 0.0f, (float) sampleRate); sideHp2.set (150.0f, 0.0f, (float) sampleRate);
    reset();
}

void FxChain::reset()
{
    chorus.reset(); reverb.reset(); delayBuf.clear(); writePos = 0; fbStateL = fbStateR = 0;
    for (auto& a : ap) { std::fill (a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    sideHp.reset(); sideHp2.reset();
}

void FxChain::process (juce::AudioBuffer<float>& buffer, const FxParams& p, double bpm)
{
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // ---- stereo width (mono-compatible: L+R stays the same, the bass stays in the centre)
    widthSm.setTargetValue (p.width);
    if (p.width > 0.001f || widthSm.isSmoothing())
    {
        auto* l = buffer.getWritePointer (0); auto* r = buffer.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float w = widthSm.getNextValue();
            const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]);
            float d = mid;
            for (auto& a : ap) d = a.process (d);
            float lp, bp, hp, lp2, bp2, hp2;
            sideHp.process (d, lp, bp, hp);
            sideHp2.process (hp, lp2, bp2, hp2);
            const float s = side + w * 3.0f * hp2;
            l[i] = mid + s; r[i] = mid - s;
        }
    }

    // ---- chorus
    if (p.chorusMix > 0.001f)
    {
        chorus.setRate (p.chorusRate);
        chorus.setDepth (0.1f + 0.6f * p.chorusDepth);
        chorus.setCentreDelay (7.0f + 8.0f * p.chorusDepth);
        chorus.setFeedback (0.1f);
        chorus.setMix (p.chorusMix * 0.5f);
        chorus.process (ctx);
    }

    // ---- delay (stereo / ping-pong, darkened feedback)
    if (p.delayMix > 0.001f)
    {
        double ms = p.delaySync ? divisionToBeats (p.delayDiv) * 60000.0 / juce::jmax (20.0, bpm) : p.delayTime;
        ms = juce::jlimit (5.0, 4000.0, ms);
        delaySamples.setTargetValue ((float) (ms * 0.001 * sr));
        const int len = delayBuf.getNumSamples();
        auto* dl = delayBuf.getWritePointer (0); auto* dr = delayBuf.getWritePointer (1);
        auto* l = buffer.getWritePointer (0);    auto* r = buffer.getWritePointer (1);
        const float fb = p.delayFeedback, damp = 0.35f;
        for (int i = 0; i < n; ++i)
        {
            const float ds = delaySamples.getNextValue();
            double rp = writePos - ds; while (rp < 0) rp += len;
            const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % len;
            const float yl = dl[i0] + (dl[i1] - dl[i0]) * fr;
            const float yr = dr[i0] + (dr[i1] - dr[i0]) * fr;
            fbStateL += (yl - fbStateL) * (1.0f - damp);
            fbStateR += (yr - fbStateR) * (1.0f - damp);
            const float inL = l[i], inR = r[i];
            if (p.pingPong)
            {
                dl[writePos] = (inL + inR) * 0.5f + fbStateR * fb;
                dr[writePos] = fbStateL * fb;
            }
            else
            {
                dl[writePos] = inL + fbStateL * fb;
                dr[writePos] = inR + fbStateR * fb;
            }
            l[i] = inL + yl * p.delayMix;
            r[i] = inR + yr * p.delayMix;
            if (++writePos >= len) writePos = 0;
        }
    }

    // ---- reverb
    if (p.reverbMix > 0.001f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.69f * p.reverbSize;
        rp.damping = p.reverbDamp;
        rp.wetLevel = p.reverbMix * 0.6f;
        rp.dryLevel = 1.0f - p.reverbMix * 0.35f;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        reverb.process (ctx);
    }

    master.setTargetValue (juce::Decibels::decibelsToGain (p.master, -48.0f));
    for (int i = 0; i < n; ++i)
    {
        const float g = master.getNextValue();
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            float& s = buffer.getWritePointer (c)[i];
            s *= g;
            // gentle safety clipper
            if (std::abs (s) > 0.9f) s = std::copysign (0.9f + 0.1f * fastTanh ((std::abs (s) - 0.9f) * 10.0f), s);
        }
    }
}
} // namespace ef
