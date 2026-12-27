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
    clear.prepare (sampleRate); amp.prepare (sampleRate, blockSize); flanger.prepare (sampleRate); lofi.prepare (sampleRate); room.prepare (sampleRate);
    reset();
}

void FxChain::resetModules()
{
    clear.reset(); gate.reset(); comp.reset(); trans.reset(); amp.reset(); eq.reset(); phaser.reset(); flanger.reset(); ring.reset(); trem.reset(); lofi.reset(); room.reset(); lim.reset();
    std::fill (std::begin (was), std::end (was), false); tapeWow = 0; telHp[0] = telHp[1] = 0;
}

void FxChain::insertsBefore (float* l, float* r, int n, const FxParams& p)
{
    if (begin (0, p.gateOn)) gate.reset();                                                  if (p.gateOn) gate.process (l, r, n, p, sr);
    if (begin (1, p.compOn)) comp.reset();                                                  if (p.compOn) comp.process (l, r, n, p, sr); else comp.shown.store (0, std::memory_order_relaxed);
    const bool tr = std::abs (p.trnAtk) > 0.004f || std::abs (p.trnSus) > 0.004f;
    if (begin (2, tr)) trans.reset();                                                       if (tr) trans.process (l, r, n, p, sr);
    if (begin (3, p.drvOn)) amp.reset();                                                    if (p.drvOn) amp.process (l, r, n, p);
    if (begin (4, p.eqOn)) eq.reset();                                                      if (p.eqOn) eq.process (l, r, n, p, sr);
}

void FxChain::insertsAfter (float* l, float* r, int n, const FxParams& p, double bpm, double songPpq)
{
    if (begin (5, p.phsOn)) phaser.reset();                                                 if (p.phsOn) phaser.process (l, r, n, p, sr);
    if (begin (6, p.flgOn)) flanger.reset();                                                if (p.flgOn) flanger.process (l, r, n, p, sr);
    const bool rg = p.rngMix > 0.004f; if (begin (7, rg)) ring.reset();                     if (rg) ring.process (l, r, n, p, sr);
    if (begin (8, p.trmOn)) trem.reset();                                                   if (p.trmOn) trem.process (l, r, n, p, sr, bpm, songPpq);
    if (begin (9, p.lofOn)) lofi.reset();                                                   if (p.lofOn) lofi.process (l, r, n, p, sr);
}

void FxChain::reset()
{
    resetModules(); widthModeNow = -1;
    chorus.reset(); reverb.reset(); delayBuf.clear(); writePos = 0; fbStateL = fbStateR = 0;
    for (auto& a : ap) { std::fill (a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; }
    sideHp.reset(); sideHp2.reset();
    written = 0; idle = true; snap = true; reverbOn = false; silentRun = 0;
}

void FxChain::process (juce::AudioBuffer<float>& buffer, const FxParams& p, double bpm, double songPpq, const juce::AudioBuffer<float>* around)
{
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;
    const bool silentIn = buffer.getMagnitude (0, n) < 1.0e-9f && (around == nullptr || around->getMagnitude (0, n) < 1.0e-9f);
    if (silentIn && idle) { buffer.clear(); snap = true; return; }
    if (idle)
    {
        // after a pause the chorus always starts the same way: first the values, then the reset, or it glides there from old ones
        chorus.setRate (p.chorusRate); chorus.setFeedback (0.1f); chorus.setMix (p.chorusMix * 0.5f);
        chorus.setDepth (0.1f + 0.6f * p.chorusDepth); chorus.setCentreDelay (7.0f + 8.0f * p.chorusDepth);
        chorus.reset(); resetModules(); idle = false; silentRun = 0;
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

    insertsBefore (buffer.getWritePointer (0), buffer.getWritePointer (1), n, p);

    // ---- stereo width (mono-compatible: L+R stays the same, the bass stays in the centre)
    widthSm.setTargetValue (p.width);
    if (widthModeNow != p.widthMode) { widthModeNow = p.widthMode; clear.reset(); for (auto& a : ap) { std::fill (a.buf.begin(), a.buf.end(), 0.0f); a.pos = 0; } sideHp.reset(); sideHp2.reset(); }
    if (p.width > 0.001f || widthSm.isSmoothing())
    {
        auto* l = buffer.getWritePointer (0); auto* r = buffer.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float w = widthSm.getNextValue();
            const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]);
            if (p.widthMode == 0)
            {
                const float s = side + 3.0f * w / (1.0f + 0.8f * w) * clear.process (mid);
                l[i] = mid + s; r[i] = mid - s;
                continue;
            }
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

    insertsAfter (buffer.getWritePointer (0), buffer.getWritePointer (1), n, p, bpm, songPpq);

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
        const float fb = p.delayFeedback, damp = p.delayType == 0 ? 0.35f : std::exp (-kTwoPi * (p.delayType == 1 ? 3400.0f : (p.delayType == 2 ? 1500.0f : 2600.0f)) / (float) sr);
        const bool tape = p.delayType == 1, colour = p.delayType != 0; const float thin = 1.0f - std::exp (-kTwoPi * (p.delayType == 3 ? 550.0f : 110.0f) / (float) sr);
        for (int i = 0; i < n; ++i)
        {
            float ds = delaySamples.getNextValue();
            if (tape) { tapeWow += 0.7f / (float) sr; if (tapeWow >= 1) tapeWow -= 1; ds *= 1.0f + 0.0011f * std::sin (kTwoPi * tapeWow) + 0.00025f * std::sin (kTwoPi * 8.0f * tapeWow); ds = std::min (ds, (float) (len - 8)); }
            double rp = writePos - ds; while (rp < 0) rp += len;
            const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % len;
            const bool valid = ds + 1.0f <= (float) written;
            float yl = valid ? dl[i0] + (dl[i1] - dl[i0]) * fr : 0.0f;
            float yr = valid ? dr[i0] + (dr[i1] - dr[i0]) * fr : 0.0f;
            fbStateL += (yl - fbStateL) * (1.0f - damp);
            fbStateR += (yr - fbStateR) * (1.0f - damp);
            if (colour)
            {
                // the repeats themselves are coloured, and lose more with every round
                telHp[0] += (fbStateL - telHp[0]) * thin; telHp[1] += (fbStateR - telHp[1]) * thin;
                yl = fbStateL - telHp[0]; yr = fbStateR - telHp[1];
                if (tape) { yl = fastTanh (yl * 1.3f) * 0.8f; yr = fastTanh (yr * 1.3f) * 0.8f; }
            }
            const float backL = colour ? yl : fbStateL, backR = colour ? yr : fbStateR;
            const float inL = l[i], inR = r[i];
            if (p.pingPong)
            {
                dl[writePos] = (inL + inR) * 0.5f + backR * fb;
                dr[writePos] = backL * fb;
            }
            else
            {
                dl[writePos] = inL + backL * fb;
                dr[writePos] = inR + backR * fb;
            }
            const float mix = delayMixSm.getNextValue();
            l[i] = inL + yl * mix;
            r[i] = inR + yr * mix;
            if (++writePos >= len) writePos = 0;
            if (written < len) ++written;
        }
    }
    else { written = 0; fbStateL = fbStateR = 0; telHp[0] = telHp[1] = 0; }       // switched off: the next use starts with an empty line

    // ---- reverb. juce::Reverb doubles the dry level and triples the wet one; the factors here undo that, so the dry
    // sound keeps its level when the knob leaves zero.
    const bool newRoom = p.reverbMix > 0.001f && p.reverbType > 0;
    if (begin (10, newRoom)) room.reset();
    if (newRoom)
    {
        if (reverbOn) { reverb.reset(); reverbOn = false; }
        room.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, p, 1.0f - p.reverbMix * 0.35f, p.reverbMix * 0.8f);
    }
    else if (p.reverbMix > 0.001f)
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

    if (around != nullptr) for (int c = 0; c < 2; ++c) buffer.addFrom (c, 0, *around, c, 0, n);
    if (begin (11, p.limOn)) lim.reset();
    if (p.limOn) lim.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, p, sr);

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
    if (silentRun > hold + (newRoom ? (int) (0.001 * p.reverbPre * sr) : 0)) { idle = true; written = 0; fbStateL = fbStateR = 0; if (reverbOn) reverb.reset(); }
}
} // namespace ef
