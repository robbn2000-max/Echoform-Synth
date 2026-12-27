#include "SynthEngine.h"
#include "Wavetable.h"

namespace ef
{
static constexpr int kCtrl = 16; // control rate divider

namespace
{
// low-pass for the way back from 4x: windowed sinc, pass band to 18 kHz at 44.1 kHz, about 60 dB from 27 kHz on
struct HalfTable
{
    alignas (32) float c[64];
    HalfTable()
    {
        double sum = 0; double d[64];
        for (int i = 0; i < 64; ++i)
        {
            const double x = i - 31.5, fc = 0.127, r = x / 32.0;
            auto i0 = [] (double v) { double s = 1, t = 1; for (int k = 1; k < 20; ++k) { t *= (v / (2 * k)) * (v / (2 * k)); s += t; } return s; };
            d[i] = std::sin (2 * juce::MathConstants<double>::pi * fc * x) / (juce::MathConstants<double>::pi * x) * i0 (5.6 * std::sqrt (1 - r * r)) / i0 (5.6);
            sum += d[i];
        }
        for (int i = 0; i < 64; ++i) c[i] = (float) (d[i] / sum);
    }
};
const HalfTable decimation;
}

float SynthVoice::Decimator::read() const
{
    const float* h = hist + pos; float acc[8] {};
    for (int i = 0; i < taps; i += 8) for (int k = 0; k < 8; ++k) acc[k] += h[i + k] * decimation.c[i + k];
    return acc[0] + acc[1] + acc[2] + acc[3] + acc[4] + acc[5] + acc[6] + acc[7];
}

void SynthVoice::prepare (double sampleRate) { sr = sampleRate; f1.reset(); f2.reset(); f1R.reset(); f2R.reset(); }

void SynthVoice::prepareStrings() { for (auto& o : str) for (auto& s : o) s.b.assign ((size_t) juce::nextPowerOfTwo ((int) (sr / 26.0) + 16), 0.0f); }

inline float SynthVoice::StringLine::tick (float period, float loss, float a, float exCoef, float level, float pick, float pickup, float clickAmt)
{
    if (wait > 0) { --wait; return 0.0f; }
    if (burst < 0) burst = (int) period;
    float e = 0;
    if (burst > 0) { --burst; e = rng.nextBi() * level; }
    ex += (e - ex) * exCoef; ex2 += (ex - ex2) * exCoef;
    // one trip around the string: read a period back (cubic), lose some treble, lose some level
    const float d = std::max (2.0f, period - 1.0f - a / (1.0f - a)); const int k = (int) d; const float f = d - (float) k;
    const float xm = at (k - 1), x0 = at (k), x1 = at (k + 1), x2 = at (k + 2), c = (x1 - xm) * 0.5f, v = x0 - x1, ww = c + v, aa = ww + v + (x2 - x0) * 0.5f, bb = ww + aa;
    const float y = ((aa * f - bb) * f + c) * f + x0;
    lp = y + (lp - y) * a;
    const float x = lp * loss + ex2;
    w = (w + 1) & ((int) b.size() - 1); b[(size_t) w] = x;
    // picked and picked up at one spot: partials with a node there are missing
    const float pp = pick * period, pu = pickup * period;
    float o = x - 0.92f * read (pp) - 0.85f * read (pu) + 0.78f * read (pp + pu);
    if (click > 1.0e-4f) { o += rng.nextBi() * click * clickAmt; click *= 0.994f; }
    return o;
}

void SynthVoice::start (int n, float vel, float startPitch, bool retrigger, uint32_t seed)
{
    note = n; velocity = vel; targetPitch = (float) n; held = true; sustained = false;
    currentPitch = startPitch < 0 ? (float) n : startPitch;
    if (! active || retrigger)
    {
        if (! active)
        {
            phaseA = phaseB = phaseSub = 0; f1.reset(); f2.reset(); f1R.reset(); f2R.reset();
            rng.seed (seed); driftValue = driftTarget = 0; lastB = 0; dcL = dcR = 0; drvPrevL = drvPrevR = 0; fresh = true;
            // unison voices start at random phases (no phasey "all start together" attack)
            for (auto& ph : phaseU) ph = rng.next01();
        }
        lfoPhase = 0; lfoTime = 0; lfoSh = rng.nextBi();
        amp.noteOn(); mod.noteOn(); dropT = 0; burstPos = 0; burstNew = true;
    }
    if (! active || retrigger) plucked = false;
    active = true; ctrlCounter = 0; fading = 0; fadeGain = 1;
}

// log(cosh(u)), the antiderivative of tanh, without overflow for large |u|
static inline float logCosh (float u)
{
    const float a = std::abs (u);
    return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f;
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
        return v - (2.0f * pw - 1.0f);   // narrow pulses carry a DC offset that would thump and eat headroom
    };
    switch (seg)
    {
        case 0:  return fr <= 0.0f ? sine() : sine() * (1.0f - fr) + tri() * fr;
        case 1:  return tri() * (1.0f - fr) + saw() * fr;
        case 2:  return saw() * (1.0f - fr) + pulse (0.5f) * fr;
        default: return pulse (0.5f - 0.42f * fr);
    }
}

void SynthVoice::render (float* outL, float* outR, int n, const SynthParams& p, const ModState& m)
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
    if (fresh)
    {
        lfoSmooth = 0;
        const bool bends = p.fmAmount > 0 || p.fmEnv > 0 || p.oscAWarpMode > 0 || p.oscBWarpMode > 0 || (p.wheelTarget == 2 && p.wheelAmount > 0 && wheel > 0);
        const float top = currentPitch + std::max (p.oscAOct * 12.0f + p.oscASemi, bends || p.oscMix > 0 || p.mixEnv > 0 ? p.oscBOct * 12.0f + p.oscBSemi : -99.0f);
        const bool legato = p.voiceMode != 0;     // the same voice goes on to play higher notes without starting anew
        // aliasing depends on pitch relative to the sample rate: at 88.2/96 kHz and up every threshold sits an octave higher
        const float hiRate = fsr >= 88000.0f ? 12.0f : 0.0f;
        over = (bends && (top > 40.0f + hiRate || legato)) || (p.fltDrive > 0 && legato) || (p.fltDrive > 0 && top > 57.0f + hiRate) || top > 84.0f + hiRate ? 4 : 1;
        decL.clear(); decR.clear();
    }
    const bool strA = p.oscAType == 2 && ! str[0][0].b.empty(), strB = p.oscBType == 2 && ! str[0][0].b.empty(), strings = strA || strB;
    if (strings && fresh) over = 1;           // a string is made at the normal rate; the amplifier behind it oversamples itself
    if (strings && ! plucked)
    {
        plucked = true;
        const float apart = 0.009f * p.uniWidth * fsr;                    // two takes never start at the same moment, nor two strings of a chord
        for (int o = 0; o < 2; ++o) for (int k = 0; k < 2; ++k) str[o][k].pluck (rng.nextU(), (int) (rng.next01() * ((k == 1 ? apart : 0.0f) + (o == 1 ? 0.004f * fsr : 0.0f))));
    }
    const int os = over; const float osInv = 1.0f / (float) os;
    const Wavetable* const analog = analogMorphTable();   // band-limited Analog-Morph shapes
    const float dcCoef = 1.0f - std::exp (-kTwoPi * 4.0f / fsr);
    const float knob = 1.0f - std::exp (-(float) kCtrl / (0.003f * fsr));
    const float lfoCoef = p.lfoWave < 2 ? 1.0f : 1.0f - std::exp (-(float) kCtrl / (0.0012f * fsr));   // jumps of saw, square and random are rounded

    // unison on oscillator A: voices spread symmetrically in pitch (up to +-50 ct) and stereo
    const int U = std::clamp (p.uniVoices, 1, maxUnison);
    float uL[maxUnison], uR[maxUnison];
    for (int k = 0; k < U; ++k)
    {
        const float pos = U > 1 ? (float) k / (float) (U - 1) * 2.0f - 1.0f : 0.0f;   // -1..1
        const float pan = pos * p.uniWidth;
        const float norm = U > 1 ? 1.0f / std::sqrt ((float) U) : 1.0f;
        uL[k] = std::sqrt (1.0f - pan) * norm;      // equal power; the stack keeps the level of one voice
        uR[k] = std::sqrt (1.0f + pan) * norm;
    }
    const bool stereo = U > 1;
    // hit series (claps): short decaying hits before the main envelope is heard at full length
    if (burstNew) { burstGap = std::max (1, (int) (p.burstTime * 0.001f * fsr)); burstLen = (std::clamp (p.burstHits, 1, 6) - 1) * burstGap; burstNew = false; }
    const float burstCoef = 4.2f / (float) burstGap;

    for (int i = 0; i < n; ++i)
    {
        if (ctrlCounter-- <= 0)
        {
            ctrlCounter = kCtrl - 1;
            const float dtc = (float) kCtrl / fsr;
            // glide
            currentPitch = glideCoef > 0 ? targetPitch + (currentPitch - targetPitch) * glideCoef : targetPitch;
            // drift
            // slow analog drift: a new target roughly every 0.3 s, glided towards over ~0.2 s
            if (rng.next01() < 0.002f) driftTarget = rng.nextBi();
            driftValue += (driftTarget - driftValue) * 0.004f;
            // lfo
            lfoTime += dtc;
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
            lfoSmooth = fresh ? lfoValue : lfoSmooth + (lfoValue - lfoSmooth) * lfoCoef;
            const float lfoDepthFade = kFade.to (p.lfoDelay <= 0.001f ? 1.0f : std::clamp (lfoTime / p.lfoDelay, 0.0f, 1.0f), knob, fresh);
            const float lfo = lfoSmooth * lfoDepthFade;
            const float modEnv = mod.v * modVel;
            const float sWaveA = kWaveA.to (waveA, knob, fresh), sFm = kFm.to (fmBase, knob, fresh), sMix = kMix.to (p.oscMix, knob, fresh);
            const float sVib = kVib.to (vib, knob, fresh), sWheel = kWheel.to (fltWheel, knob, fresh), sBend = kBend.to (bendSemis, knob, fresh);
            const float sFineA = kFineA.to (p.oscAFine, knob, fresh), sFineB = kFineB.to (p.oscBFine, knob, fresh);
            const float sWarpA = kWarpA.to (p.oscAWarp, knob, fresh), sWarpB = kWarpB.to (p.oscBWarp, knob, fresh);
            const float sCut = kCut.to (std::log2 (std::max (1.0f, p.cutoff)), knob, fresh), sReso = kReso.to (p.reso, knob, fresh), sFltEnv = kFltEnv.to (p.fltEnv, knob, fresh);
            waveBR.to (kWaveB.to (p.oscBWave, knob, fresh), kCtrl, fresh);
            warpAR.to (sWarpA, kCtrl, fresh); warpBR.to (sWarpB, kCtrl, fresh);
            noiseAR.to (kNoiseA.to (p.oscANoise, knob, fresh), kCtrl, fresh); noiseBR.to (kNoiseB.to (p.oscBNoise, knob, fresh), kCtrl, fresh);
            subR.to (kSub.to (p.subLevel, knob, fresh), kCtrl, fresh); driveR.to (kDrive.to (p.fltDrive, knob, fresh), kCtrl, fresh);
            float drop = 0;
            if (p.dropAmt > 0)
            {
                const float u = dropT / std::max (0.001f, p.dropTime);
                drop = u < 12.0f ? p.dropAmt * std::exp (-(p.dropCurve == 1.0f ? u : std::pow (u, p.dropCurve))) : 0.0f;
                dropT += dtc;
            }

            float pitchA = currentPitch + p.oscAOct * 12.0f + p.oscASemi + sFineA * 0.01f + sBend
                         + sVib * sVib * 1.0f * lfo + p.pitchEnv * std::abs (p.pitchEnv) * 48.0f * modEnv + drop
                         + p.drift * 0.25f * driftValue;
            float pitchB = pitchA - p.oscAOct * 12.0f - p.oscASemi - sFineA * 0.01f
                         + p.oscBOct * 12.0f + p.oscBSemi + sFineB * 0.01f - p.drift * 0.12f * driftValue;
            const float nyq = fsr * 0.5f;
            incA   = std::min (midiToHz (pitchA), nyq) / fsr;
            incB   = std::min (midiToHz (pitchB), nyq) / fsr;
            incSub = incA * 0.5f;
            waveR.to (std::clamp (sWaveA + p.waveEnv * modEnv, 0.0f, 1.0f), kCtrl, fresh);
            mixR.to (std::clamp (sMix + p.mixEnv * modEnv, 0.0f, 1.0f), kCtrl, fresh);
            float fm = std::clamp (sFm + p.fmEnv * modEnv, 0.0f, 1.0f);
            const float fmTarget = fm * fm * 2.5f;
            fmR.to (fmTarget, kCtrl, fresh);
            // a warped phase runs faster than the note in parts of the cycle (sync: everywhere, bends: up to their
            // steepest slope); the table level has to leave room for that or the extra partials fold back
            auto warpFac = [] (int mode, float w)
            {
                switch (mode)
                {
                    case 1:  return 1.0f + 7.0f * w;
                    case 2: case 3: return 1.0f + 4.0f * w;
                    case 4:  return 1.0f + 3.0f * w;
                    default: return 1.0f;
                }
            };
            // sync runs the slave up to 8 times the note; on very high notes that would put its own fundamental past
            // the Nyquist frequency, where it can only fold back. The amount is held where the slave stays audible.
            syncCapA = p.oscAWarpMode == 1 ? std::clamp ((0.36f / std::max (incA, 1.0e-6f) - 1.0f) / 7.0f, 0.0f, 1.0f) : 1.0f;
            syncCapB = p.oscBWarpMode == 1 ? std::clamp ((0.36f / std::max (incB, 1.0e-6f) - 1.0f) / 7.0f, 0.0f, 1.0f) : 1.0f;
            const float warpFacA = warpFac (p.oscAWarpMode, std::min (sWarpA, syncCapA)), warpFacB = warpFac (p.oscBWarpMode, std::min (sWarpB, syncCapB));
            levelA = Wavetable::levelFor (incA * osInv * (1.0f + fmTarget) * warpFacA);
            levelB = Wavetable::levelFor (incB * osInv * warpFacB);

            float cutOct = sFltEnv * 7.0f * modEnv + p.fltKey * (currentPitch - 60.0f) / 12.0f
                         + p.lfoFilter * 3.0f * lfo + sWheel;
            const float fc = std::exp2 (sCut + cutOct);
            f1.set (fc, sReso, fsr);
            f2.set (fc, sReso * 0.6f, fsr);
            if (stereo) { f1R.set (fc, sReso, fsr); f2R.set (fc, sReso * 0.6f, fsr); }
            tremR.to (1.0f - kTrem.to (p.lfoAmp, knob, fresh) * 0.5f * (1.0f - lfo), kCtrl, fresh);
            velR.to (kVel.to (velGain, knob, fresh), kCtrl, fresh);
            if (stereo)
                if (const float det = kDetune.to (p.uniDetune, knob, fresh); std::abs (det - detuneShown) > 1e-6f || unisonShown != U)
                {
                    detuneShown = det; unisonShown = U;
                    for (int k = 0; k < U; ++k)
                    {
                        // slightly uneven spacing avoids a periodic, "mechanical" beat pattern
                        const float pos = (float) k / (float) (U - 1) * 2.0f - 1.0f, uneven = U > 2 ? 1.0f + 0.13f * std::sin (2.3f * (float) k + 0.7f) : 1.0f;
                        uRatio[k] = std::exp2 (pos * uneven * det * det * 50.0f / 1200.0f);
                    }
                }
            if (strings)
            {
                const float det = p.uniDetune * p.uniDetune * 25.0f / 1200.0f; const float pi[2] { pitchA, pitchB }, wv[2] { std::clamp (sWaveA + p.waveEnv * modEnv, 0.0f, 1.0f), kWaveB.v }, dm[2] { sWarpA, sWarpB };
                for (int o = 0; o < 2; ++o)
                {
                    const float f = std::clamp (midiToHz (pi[o]), 27.0f, fsr * 0.2f), per = fsr / f, wave = wv[o], dampen = dm[o], hard = 0.5f + 0.5f * velocity;
                    strPeriod[o][0] = U > 1 ? per * std::exp2 (det) : per; strPeriod[o][1] = per * std::exp2 (-det);
                    const float t60 = 9.0f * std::exp (-5.2f * dampen) * std::pow (110.0f / f, 0.22f);
                    strLoss[o] = std::pow (10.0f, -3.0f / (std::max (0.02f, t60) * f));
                    const float hz = 23000.0f * std::exp2 (-4.2f * std::pow (dampen, 0.7f)) * (0.75f + 0.25f * wave);
                    strDamp[o] = std::exp (-kTwoPi * std::min (hz, fsr * 0.4f) / fsr);
                    strEx[o] = 1.0f - std::exp (-kTwoPi * std::min (fsr * 0.4f, 900.0f * std::exp2 (3.7f * wave) * hard) / fsr);
                    strLevel[o] = 1.15f / std::sqrt (strEx[o]) * (1.0f + 0.5f * dampen); strPick[o] = 0.26f - 0.18f * wave; strPickup[o] = 0.19f - 0.12f * wave;
                }
            }
            fresh = false;
        }
        const float curWaveA = waveR.next(), curMix = mixR.next(), fmIdx = fmR.next();
        const float waveB = waveBR.next(), warpA = std::min (warpAR.next(), syncCapA), warpB = std::min (warpBR.next(), syncCapB), noiseA = noiseAR.next(), noiseB = noiseBR.next();
        const float subGain = subR.next(), drive = driveR.next(), driveGain = 1.0f + drive * 6.0f, driveNorm = drive > 1e-5f ? 1.0f / std::sqrt (driveGain) : 1.0f;

        const float nzA = noiseA > 1e-5f ? rng.nextBi() * noiseA : 0.0f, nzB = noiseB > 1e-5f ? rng.nextBi() * noiseB : 0.0f;
        const float sub = subGain > 1e-5f ? std::sin (kTwoPi * (float) phaseSub) * subGain : 0.0f;
        phaseSub += incSub; if (phaseSub >= 1.0) phaseSub -= 1.0;
        const float sA = incA * osInv, sB = incB * osInv;
        float xL = 0, xR = 0;
        const Wavetable* const tabB = (p.oscBType == 1 && p.tableB != nullptr) ? p.tableB : analog;
        const Wavetable* const tabA = (p.oscAType == 1 && p.tableA != nullptr) ? p.tableA : analog;
        const auto rowA = tabA->row (curWaveA, levelA), rowB = tabB->row (waveB, levelB);
        // an oscillator B that is neither heard nor used for FM is not computed (its phase runs on)
        const bool needB = curMix > 0.0f || mixR.v > 0.0f || fmIdx > 0.0f || fmR.v > 0.0f;
        float strL[2] {}, strR[2] {};
        if (strings)
            for (int o = 0; o < 2; ++o)
                if (o == 0 ? strA : (strB && needB))
                {
                    const float clickAmt = (o == 0 ? noiseA : noiseB) * 1.5f;
                    const float s0 = str[o][0].tick (strPeriod[o][0], strLoss[o], strDamp[o], strEx[o], strLevel[o], strPick[o], strPickup[o], clickAmt);
                    if (! stereo) { strL[o] = strR[o] = s0; continue; }
                    const float s1 = str[o][1].tick (strPeriod[o][1], strLoss[o], strDamp[o], strEx[o], strLevel[o], strPick[o], strPickup[o], clickAmt);
                    const float in = std::sqrt (0.5f + 0.5f * p.uniWidth), across = std::sqrt (std::max (0.0f, 0.5f - 0.5f * p.uniWidth));
                    strL[o] = s0 * in + s1 * across; strR[o] = s1 * in + s0 * across;
                }
        for (int o = 0; o < os; ++o)
        {
            // oscillator B
            float b = 0.0f;
            if (needB) b = Wavetable::read (rowB, p.oscBWarpMode > 0 ? warpPhase ((float) phaseB, p.oscBWarpMode, warpB) : (float) phaseB);
            if (needB && p.oscBWarpMode == 1)
            {
                const float tp = (float) phaseB, dt = std::min (0.5f, sB);
                if (tp < dt || tp > 1.0f - dt)
                    b += 0.5f * (Wavetable::read (rowB, 0.0f) - Wavetable::read (rowB, warpPhase (0.99999f, 1, warpB))) * polyBlep (tp, dt);
            }
            if (noiseB > 1e-5f && ! strB) b = b * (1.0f - noiseB) + nzB;
            float bR = b; if (strB) { b = strL[1]; bR = strR[1]; }
            phaseB += sB; if (phaseB >= 1.0) phaseB -= 1.0;

            // oscillator A (phase modulated by B), optionally as a unison stack
            const float push = fmIdx * b;
            auto oscA = [&] (double ph, float inc)
            {
                float ta = (float) ph;
                if (push != 0.0f) { ta += push; ta -= std::floor (ta); }
                float v = Wavetable::read (rowA, p.oscAWarpMode > 0 ? warpPhase (ta, p.oscAWarpMode, warpA) : ta);
                if (p.oscAWarpMode == 1)
                {
                    // hard sync: the wave restarts mid-cycle at every wrap; a band-limited step smooths that jump
                    const float dt = std::min (0.5f, inc * (1.0f + fmIdx));
                    if (ta < dt || ta > 1.0f - dt)
                    {
                        const float jump = Wavetable::read (rowA, 0.0f) - Wavetable::read (rowA, warpPhase (0.99999f, 1, warpA));
                        v += 0.5f * jump * polyBlep (ta, dt);
                    }
                }
                return v;
            };
            float aL = 0, aR = 0;
            if (strA) { aL = strL[0]; aR = strR[0]; }
            else if (! stereo) aL = aR = oscA (phaseA, sA);
            else
                for (int k = 0; k < U; ++k)
                {
                    const float inc = sA * uRatio[k];
                    const float v = oscA (phaseU[k], inc);
                    aL += v * uL[k]; aR += v * uR[k];
                    phaseU[k] += inc; if (phaseU[k] >= 1.0) phaseU[k] -= 1.0;
                }
            if (noiseA > 1e-5f && ! strA) { aL = aL * (1.0f - noiseA) + nzA; aR = aR * (1.0f - noiseA) + nzA; }
            phaseA += sA; if (phaseA >= 1.0) phaseA -= 1.0;

            auto mixDown = [&] (float a, float bb, float& prev)
            {
                const float x = a * (1.0f - curMix) + bb * curMix + sub;
                if (drive <= 1e-5f) { prev = 0.0f; return x; }
                // tanh with first-order antiderivative anti-aliasing: the slope of log(cosh) between two samples
                // instead of tanh at a point, so the hard edges of strong drive do not fold back into the audio band
                const float u = x * driveGain, du = u - prev;
                float sh;
                if (std::abs (du) > 1.0e-3f) sh = (logCosh (u) - logCosh (prev)) / du;
                else sh = fastTanh (0.5f * (u + prev));
                prev = u;
                const float shaped = sh * driveNorm;
                return drive < 0.05f ? x + (shaped - x) * drive * 20.0f : shaped;     // fades in, no jump when the knob leaves zero
            };
            xL = mixDown (aL, b, drvPrevL);
            xR = stereo ? mixDown (aR, bR, drvPrevR) : xL;
            if (os > 1) { decL.push (xL); if (stereo) decR.push (xR); }
        }
        if (os > 1) { xL = decL.read(); if (stereo) xR = decR.read(); }

        auto filtered = [&] (float x, Svf& fa, Svf& fb)
        {
            float lp, bp, hp;
            fa.process (x, lp, bp, hp);
            switch (p.fltMode)
            {
                case 0:  return lp;
                case 1:  { float lp2, bp2, hp2; fb.process (lp, lp2, bp2, hp2); return lp2; }
                case 2:  return bp * (fa.k * 0.5f + 0.5f);
                case 3:  return hp;
                default: return lp + hp;
            }
        };
        float yL = filtered (xL, f1, f2);
        dcL += (yL - dcL) * dcCoef; yL -= dcL;
        float yR = yL;
        if (stereo) { yR = filtered (xR, f1R, f2R); dcR += (yR - dcR) * dcCoef; yR -= dcR; }

        const float e = amp.next();
        mod.next();
        float g = e * velR.next() * tremR.next() * 0.35f;
        if (burstPos < burstLen) { g *= std::exp (-burstCoef * (float) (burstPos % burstGap)); ++burstPos; }
        if (fading > 0) { fadeGain *= fading; g *= fadeGain; }
        if (outR != nullptr) { outL[i] += yL * g; outR[i] += yR * g; }
        else outL[i] += 0.5f * (yL + yR) * g;
        if (! amp.active()) { active = false; mod.reset(); break; }
        if (fading > 0 && fadeGain < 1.0e-4f) { amp.reset(); active = false; mod.reset(); break; }
    }
}

// ============================================================ engine
void SynthEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto& v : voices) { v.prepare (sampleRate); v.prepareStrings(); v.kill(); }
    heldNotes.clear(); heldNotes.reserve (128); restart();
    scratch.assign (4096, 0.0f); scratchR.assign (4096, 0.0f);
    gain.reset (sampleRate, 0.03); gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.level));
}

void SynthEngine::settle() { gain.setCurrentAndTargetValue (params.on ? juce::Decibels::decibelsToGain (params.level, -48.0f) : 0.0f); }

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
    if (! gate.accept (m, params.channel)) return;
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
    if (! params.on) return;             // a switched-off synth takes no new notes (same as sampler and Bass-Labor)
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
    // switched off and faded out: stop the voices instead of computing them into a gain of 0
    if (! params.on && ! gain.isSmoothing()) { for (auto& v : voices) if (v.isActive()) v.kill(); return; }
    if ((int) scratch.size() < num) scratch.resize ((size_t) num);
    if ((int) scratchR.size() < num) scratchR.resize ((size_t) num);
    std::fill (scratch.begin(), scratch.begin() + num, 0.0f);
    std::fill (scratchR.begin(), scratchR.begin() + num, 0.0f);
    bool any = false;
    for (auto& v : voices)
        if (v.isActive()) { v.render (scratch.data(), scratchR.data(), num, params, mod); any = true; }
    if (! any && ! gain.isSmoothing()) return;
    auto* l = buffer.getWritePointer (0, start);
    auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1, start) : nullptr;
    for (int i = 0; i < num; ++i)
    {
        const float gn = gain.getNextValue();
        if (r) { l[i] += scratch[(size_t) i] * gn; r[i] += scratchR[(size_t) i] * gn; }
        else l[i] += 0.5f * (scratch[(size_t) i] + scratchR[(size_t) i]) * gn;
    }
}

void SynthEngine::renderNote (const SynthParams& p, int note, float velocity, int holdSamples,
                              int totalSamples, double sampleRate, float* out)
{
    SynthVoice v;
    v.prepare (sampleRate);
    if (p.oscAType == 2 || p.oscBType == 2) v.prepareStrings();
    v.start (note, velocity, -1.0f, true, 0xC0FFEEu);
    ModState m;
    std::fill (out, out + totalSamples, 0.0f);
    int pos = 0;
    while (pos < totalSamples && v.isActive())
    {
        int n = std::min (256, totalSamples - pos);
        if (pos < holdSamples) n = std::min (n, holdSamples - pos);
        v.render (out + pos, nullptr, n, p, m);
        pos += n;
        if (pos == holdSamples) v.release();
    }
}
} // namespace ef
