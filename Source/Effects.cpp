#include "Effects.h"
#include "DspCommon.h"

namespace ef
{
void FxChain::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate;
    spec = { sampleRate, (juce::uint32) juce::jmax (1, blockSize), 2 };
    chorus.prepare (spec);
    reverb.prepare (spec);
    delayBuf.setSize (2, (int) (sampleRate * 4.5) + 8);
    wet.setSize (2, juce::jmax (1, blockSize));
    delaySamples.reset (sampleRate, 0.25);
    master.reset (sampleRate, 0.03);
    widthSm.reset (sampleRate, 0.05);
    chorusDepthSm.reset (sampleRate, 0.05);
    delayMixSm.reset (sampleRate, 0.05);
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
    written = 0; idle = true; snap = true; reverbOn = false; silentRun = 0;
}

void FxChain::process (juce::AudioBuffer<float>& buffer, const FxParams& p, double bpm)
{
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    const bool silentIn = buffer.getMagnitude (0, n) < 1.0e-9f;
    if (silentIn && idle) { buffer.clear(); snap = true; return; }
    if (idle)
    {
        // after a pause the chorus always starts the same way: first the values, then the reset, or it glides there from old ones
        chorus.setRate (p.chorusRate); chorus.setFeedback (0.1f); chorus.setMix (p.chorusMix * 0.5f);
        chorus.setDepth (0.1f + 0.6f * p.chorusDepth); chorus.setCentreDelay (7.0f + 8.0f * p.chorusDepth);
        chorus.reset(); idle = false; silentRun = 0;
    }
    if (snap)
    {
        // nothing was sounding: start with the values as they are instead of gliding there from old ones
        widthSm.setCurrentAndTargetValue (p.width); chorusDepthSm.setCurrentAndTargetValue (p.chorusDepth);
        delayMixSm.setCurrentAndTargetValue (p.delayMix); master.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (p.master, -48.0f) * p.makeup);
        snap = false;
    }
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
        chorus.setFeedback (0.1f);
        chorus.setMix (p.chorusMix * 0.5f);
        chorusDepthSm.setTargetValue (p.chorusDepth);
        // depth also moves the centre delay: glide it in short steps so automation does not zipper
        for (int pos = 0; pos < n;)
        {
            const int len = chorusDepthSm.isSmoothing() ? std::min (32, n - pos) : n - pos;
            const float d = chorusDepthSm.isSmoothing() ? chorusDepthSm.skip (len) : chorusDepthSm.getTargetValue();
            chorus.setDepth (0.1f + 0.6f * d);
            chorus.setCentreDelay (7.0f + 8.0f * d);
            auto sub = block.getSubBlock ((size_t) pos, (size_t) len);
            juce::dsp::ProcessContextReplacing<float> subCtx (sub);
            chorus.process (subCtx);
            pos += len;
        }
    }

    // ---- delay (stereo / ping-pong, darkened feedback)
    delayMixSm.setTargetValue (p.delayMix);
    if (p.delayMix > 0.001f || delayMixSm.isSmoothing())
    {
        double ms = p.delaySync ? divisionToBeats (p.delayDiv) * 60000.0 / juce::jmax (20.0, bpm) : p.delayTime;
        ms = juce::jlimit (5.0, 4000.0, ms);
        if (written == 0) delaySamples.setCurrentAndTargetValue ((float) (ms * 0.001 * sr));
        else delaySamples.setTargetValue ((float) (ms * 0.001 * sr));
        const int len = delayBuf.getNumSamples();
        auto* dl = delayBuf.getWritePointer (0); auto* dr = delayBuf.getWritePointer (1);
        auto* l = buffer.getWritePointer (0);    auto* r = buffer.getWritePointer (1);
        const float fb = p.delayFeedback, damp = 0.35f;
        for (int i = 0; i < n; ++i)
        {
            const float ds = delaySamples.getNextValue();
            double rp = writePos - ds; while (rp < 0) rp += len;
            const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % len;
            const bool valid = ds + 1.0f <= (float) written;
            const float yl = valid ? dl[i0] + (dl[i1] - dl[i0]) * fr : 0.0f;
            const float yr = valid ? dr[i0] + (dr[i1] - dr[i0]) * fr : 0.0f;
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
            const float mix = delayMixSm.getNextValue();
            l[i] = inL + yl * mix;
            r[i] = inR + yr * mix;
            if (++writePos >= len) writePos = 0;
            if (written < len) ++written;
        }
    }
    else { written = 0; fbStateL = fbStateR = 0; }       // switched off: the next use starts with an empty line

    // ---- reverb. juce::Reverb doubles the dry level and triples the wet one; the factors here undo that, so the dry
    // sound keeps its level when the knob leaves zero.
    if (p.reverbMix > 0.001f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.69f * p.reverbSize;
        rp.damping = p.reverbDamp;
        rp.wetLevel = p.reverbMix * 0.3f;
        rp.dryLevel = 0.5f * (1.0f - p.reverbMix * 0.35f);
        rp.width = 1.0f;
        reverb.setParameters (rp);
        if (! reverbOn) { reverb.prepare (spec); reverbOn = true; }   // empty, and at the new levels at once (no memory requested)
        reverb.process (ctx);
    }
    else if (reverbOn) { reverb.reset(); reverbOn = false; }          // no old tail when it comes back

    master.setTargetValue (juce::Decibels::decibelsToGain (p.master, -48.0f) * p.makeup);
    for (int i = 0; i < n; ++i)
    {
        const float g = master.getNextValue();
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            float& s = buffer.getWritePointer (c)[i];
            s = safetyClip (s * g);
        }
    }

    // asleep once a whole delay time (or the short lines of chorus and widener) has passed without anything to hear.
    // The limit is -100 dB: juce::Reverb never fades out completely, its rounding keeps it ringing at about -115 dB.
    if (silentIn && buffer.getMagnitude (0, n) < 1.0e-5f) silentRun += n; else silentRun = 0;
    const int hold = (int) (0.12 * sr) + (written > 0 ? (int) delaySamples.getTargetValue() : 0);
    if (silentRun > hold) { idle = true; written = 0; fbStateL = fbStateR = 0; if (reverbOn) reverb.reset(); }
}
} // namespace ef
