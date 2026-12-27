#include "FxModules.h"

namespace ef
{
// ================================================================================ cabinets
namespace
{
struct Curve { std::vector<std::pair<double, double>> pts; double ripple; };
const Curve& cabCurve (int i)
{
    static const Curve c[AmpSim::numCabs] {
        { { { 20, -44 }, { 40, -24 }, { 70, -5 }, { 95, 2.5 }, { 120, 3 }, { 180, 0.5 }, { 300, -4 }, { 450, -5.5 }, { 700, -3.5 }, { 1000, -1 }, { 1600, 1.5 }, { 2400, 5 }, { 3200, 6 }, { 4000, 4.5 }, { 4800, 0 }, { 5500, -9 }, { 6500, -16 }, { 8000, -25 }, { 11000, -40 }, { 20000, -66 } }, 1.0 },
        { { { 20, -40 }, { 40, -22 }, { 80, -2 }, { 110, 2 }, { 200, 1 }, { 400, 0 }, { 800, 0.5 }, { 1300, 1.5 }, { 2200, 2.5 }, { 3000, 1.5 }, { 3800, -2 }, { 4800, -9 }, { 6000, -17 }, { 8000, -28 }, { 12000, -44 }, { 20000, -66 } }, 0.9 },
        { { { 20, -52 }, { 40, -30 }, { 80, -10 }, { 110, -2 }, { 160, 1 }, { 300, 0 }, { 600, -1 }, { 1500, 1 }, { 2800, 4 }, { 3800, 3.5 }, { 5000, 0 }, { 6000, -6 }, { 7500, -14 }, { 10000, -27 }, { 20000, -60 } }, 1.0 },
        { { { 20, -66 }, { 60, -30 }, { 120, -8 }, { 200, 2 }, { 400, 3 }, { 900, 1 }, { 1800, 2 }, { 3000, 0 }, { 4000, -6 }, { 5500, -16 }, { 8000, -30 }, { 20000, -66 } }, 1.1 },
        { { { 20, -22 }, { 30, -11 }, { 45, 0 }, { 65, 3 }, { 100, 2 }, { 200, 0 }, { 400, -2 }, { 700, -1 }, { 1200, 1 }, { 2000, 2 }, { 2800, 1 }, { 3600, -4 }, { 4800, -14 }, { 7000, -28 }, { 20000, -66 } }, 0.7 },
        { { { 20, -80 }, { 100, -50 }, { 250, -24 }, { 400, -6 }, { 700, 2 }, { 1200, 3 }, { 2200, 2 }, { 3000, -3 }, { 3800, -14 }, { 5000, -34 }, { 20000, -80 } }, 0.6 } };
    return c[i];
}

std::vector<float> makeCab (int cab, int ch, double sr, int taps)
{
    const auto& cv = cabCurve (cab);
    constexpr int order = 13, N = 1 << order;
    std::vector<std::complex<float>> spec ((size_t) N), tmp ((size_t) N);
    juce::dsp::FFT fft (order);
    // comb structure of cone, edge and floor in front of a close microphone: narrow bumps, denser and deeper towards the top
    struct Bump { double f, q, db; }; std::vector<Bump> bumps;
    auto add = [&] (uint32_t seed, double amount) { FastRandom r; r.seed (seed); for (double f = 260; f < 9000; f *= 1.10 + 0.10 * r.next01()) bumps.push_back ({ f, 5 + 9 * r.next01(), amount * r.nextBi() * (f < 900 ? 1.8 : 4.6) }); };
    add (0x2f6e2b1u * (uint32_t) (cab + 3), cv.ripple); add (0x1b873593u * (uint32_t) (cab * 2 + ch + 5), cv.ripple * 0.42);
    double norm = 0; int cnt = 0;
    std::vector<double> mag ((size_t) N / 2 + 1);
    for (int k = 0; k <= N / 2; ++k)
    {
        const double f = std::max (10.0, k * sr / N); double db = cv.pts.back().second;
        if (f <= cv.pts.front().first) db = cv.pts.front().second;
        else for (size_t i = 1; i < cv.pts.size(); ++i)
            if (f < cv.pts[i].first)
            {
                const double u = std::log (f / cv.pts[i - 1].first) / std::log (cv.pts[i].first / cv.pts[i - 1].first), s = u * u * (3 - 2 * u);
                db = cv.pts[i - 1].second + (cv.pts[i].second - cv.pts[i - 1].second) * s; break;
            }
        for (auto& b : bumps) { const double x = std::log2 (f / b.f) * b.q; if (std::abs (x) < 4) db += b.db * std::exp (-x * x); }
        mag[(size_t) k] = db;
        if (f > 90 && f < 5000) { norm += std::pow (10.0, db / 10) / f; cnt++; }
    }
    double ref = 0; for (int k = 0; k <= N / 2; ++k) { const double f = k * sr / N; if (f > 90 && f < 5000) ref += 1.0 / f; }
    const double shift = -10 * std::log10 (norm / ref);
    // minimum phase from the magnitude (folded cepstrum)
    for (int k = 0; k < N; ++k) { const int j = k <= N / 2 ? k : N - k; spec[(size_t) k] = { (float) (std::max (-90.0, mag[(size_t) j] + shift) * 0.115129254), 0.0f }; }
    fft.perform (spec.data(), tmp.data(), true);
    for (int k = 1; k < N / 2; ++k) tmp[(size_t) k] *= 2.0f;
    for (int k = N / 2 + 1; k < N; ++k) tmp[(size_t) k] = 0;
    fft.perform (tmp.data(), spec.data(), false);
    for (auto& s : spec) s = std::exp (s);
    fft.perform (spec.data(), tmp.data(), true);
    std::vector<float> h ((size_t) taps);
    for (int i = 0; i < taps; ++i) h[(size_t) i] = tmp[(size_t) i].real() * (i < taps * 3 / 4 ? 1.0f : 0.5f + 0.5f * std::cos (3.14159265f * (float) (i - taps * 3 / 4) / (float) (taps / 4)));
    return h;
}

struct AmpVoice { float g0, g1, tight, voiceF, voiceDb, asym; int stages; float body, bite, comp, out; };
const AmpVoice ampVoices[] {
    //  gain dB    tight  mid boost     asym  st  shelves      comp   out
    {  -2,  20,    20,    900,  0.0f,  0.10f, 1,  0.0f, 0.0f,  0.62f, 1.00f },      // warm
    {   2,  32,    35,    800,  2.0f,  0.22f, 2,  0.5f, 1.0f,  0.55f, 0.90f },      // tube
    {  12,  42,    70,    850,  4.0f,  0.12f, 2,  2.0f, 4.5f,  0.30f, 0.55f },      // crunch
    {  24,  58,    105,   950,  6.0f,  0.08f, 3,  4.5f, 7.0f,  0.02f, 0.30f },      // high gain
    {  22,  60,    45,    600,  3.0f,  0.35f, 2,  2.0f, 1.0f,  0.02f, 0.30f },      // fuzz
    {   0,  26,    20,    900,  0.0f,  0.00f, 0,  0.0f, 0.0f,  0.45f, 0.80f } };    // folder
}

void AmpSim::prepare (double sampleRate, int)
{
    sr = sampleRate; factor = sr < 80000 ? 4 : (sr < 160000 ? 2 : 1);
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, factor == 4 ? 2 : (factor == 2 ? 1 : 0), juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    os->initProcessing ((size_t) chunk);
    taps = std::min (1536, ((int) (0.016 * sr) + 7) & ~7);
    static juce::CriticalSection lock; static double cachedRate = 0; static std::vector<float> cache[numCabs][2];
    const juce::ScopedLock sl (lock);                     // the responses are the same for every instance in the project
    if (cachedRate != sr) { for (int c = 0; c < numCabs; ++c) for (int s = 0; s < 2; ++s) cache[c][s] = makeCab (c, s, sr, taps); cachedRate = sr; }
    for (int c = 0; c < numCabs; ++c) for (int s = 0; s < 2; ++s) ir[c][s] = cache[c][s];
    for (auto& h : hist) h.assign ((size_t) taps * 2, 0.0f);
    pre.reset (sr * factor, 0.02); out.reset (sr, 0.02); mix.reset (sr * factor, 0.02);
    reset();
}

void AmpSim::reset()
{
    if (os != nullptr) os->reset();
    for (auto& s : side) { for (auto* b : { &s.tight, &s.voice, &s.mid2, &s.low, &s.mids, &s.high, &s.top }) b->reset(); s.hp1 = s.hp2 = s.lp1 = s.dc = 0; }
    for (auto& h : hist) std::fill (h.begin(), h.end(), 0.0f);
    pos = 0; cabNow = -1; fresh = true;
}

void AmpSim::setTone (const FxParams& p)
{
    const float now[5] { (float) p.drvType, p.drvBass, p.drvMid, p.drvTreble, 0 };
    if (std::equal (now, now + 5, seen)) return;
    std::copy (now, now + 5, seen);
    const auto& v = ampVoices[juce::jlimit (0, 5, p.drvType)]; const double r = sr * factor;
    for (auto& s : side)
    {
        s.tight.highPass (v.tight, 0.6, r); s.voice.peak (v.voiceF, 0.6, v.voiceDb, r); s.mid2.lowPass (12000, 0.6, r);
        s.low.shelf (false, 130, v.body + p.drvBass * 12, r); s.mids.peak (620, 0.55, p.drvMid * 12, r); s.high.shelf (true, 2600, v.bite + p.drvTreble * 12, r); s.top.lowPass (15000, 0.7, r);
    }
}

void AmpSim::process (float* l, float* r, int n, const FxParams& p)
{
    setTone (p);
    const int type = juce::jlimit (0, 5, p.drvType); const auto& v = ampVoices[type];
    const float gdb = v.g0 + (v.g1 - v.g0) * p.drvGain, g = juce::Decibels::decibelsToGain (gdb, -90.0f);
    pre.setTargetValue (g); mix.setTargetValue (p.drvMix); out.setTargetValue (juce::Decibels::decibelsToGain (p.drvLevel, -90.0f));
    if (fresh) { pre.setCurrentAndTargetValue (g); mix.setCurrentAndTargetValue (p.drvMix); out.setCurrentAndTargetValue (out.getTargetValue()); fresh = false; }
    const float osr = (float) (sr * factor), hpA = std::exp (-kTwoPi * 70.0f / osr), dcA = std::exp (-kTwoPi * 18.0f / osr), lpA = 1 - std::exp (-kTwoPi * 9500.0f / osr);
    const int cab = juce::jlimit (0, numCabs, p.drvCab) - 1;
    if (cab != cabNow) cabNow = cab;                      // same history, other response: no gap
    for (int at = 0; at < n; at += chunk)
    {
        const int len = std::min (chunk, n - at); float* ch[2] { l + at, r + at };
        juce::dsp::AudioBlock<float> block (ch, 2, (size_t) len);
        auto up = os->processSamplesUp (block); const int m = (int) up.getNumSamples();
        auto preC = pre, mixC = mix;
        for (int c = 0; c < 2; ++c)
        {
            auto& s = side[c]; auto* d = up.getChannelPointer ((size_t) c);
            auto pr = preC, mx = mixC; float kSeen = -1, comp = 1, ka = 1, kb = 1;
            for (int i = 0; i < m; ++i)
            {
                const float dry = d[i], k = pr.getNextValue(), w = mx.getNextValue(); if (k != kSeen) { kSeen = k; comp = v.comp > 0.03f ? std::pow (std::max (1.0f, k), -v.comp) : 1.0f; ka = v.stages == 2 ? std::sqrt (k) * 1.3f : std::cbrt (k) * 1.7f; kb = std::sqrt (k / ka) * 1.4f; } float x = s.voice.process (s.tight.process (dry));
                if (type == 5) x = std::sin (x * k * 1.5707963f);
                else if (v.stages <= 1) x = fastTanh (x * k + v.asym) - fastTanh (v.asym);
                else
                {
                    // several gain stages in a row, each biased a little, with coupling capacitors in between
                    const float a = ka, b = k / a;
                    x = fastTanh (x * a + v.asym) - v.asym * 0.95f;
                    s.hp1 = x + (s.hp1 - x) * hpA; x -= s.hp1;
                    if (v.stages == 3)
                    {
                        const float b1 = kb; x = fastTanh (x * b1 - v.asym); s.lp1 += (x - s.lp1) * lpA; x = s.lp1;
                        s.hp2 = x + (s.hp2 - x) * hpA; x -= s.hp2; x = fastTanh (x * (b / b1));
                    }
                    else x = type == 4 ? juce::jlimit (-0.85f, 1.0f, x * b) : fastTanh (x * b);
                }
                x = s.high.process (s.mids.process (s.low.process (s.mid2.process (x))));
                s.dc = x + (s.dc - x) * dcA; x -= s.dc;
                x = fastTanh (x * 0.8f) * 1.25f;           // power amp
                d[i] = dry + (x * v.out * comp - dry) * w;
            }
            if (c == 1) { pre = pr; mix = mx; }
        }
        os->processSamplesDown (block);
        if (cabNow >= 0)
        {
            const int mask = taps;                         // history written twice, so that a window never wraps
            int q = pos;
            for (int c = 0; c < 2; ++c)
            {
                q = pos; auto* h = hist[c].data(); const auto* f = ir[cabNow][c].data(); auto* d = ch[c];
                for (int i = 0; i < len; ++i)
                {
                    q = q == 0 ? mask - 1 : q - 1; h[q] = h[q + mask] = d[i];
                    const float* x = h + q; float acc[8] {};
                    for (int k = 0; k < taps; k += 8) for (int j = 0; j < 8; ++j) acc[j] += x[k + j] * f[k + j];
                    d[i] = acc[0] + acc[1] + acc[2] + acc[3] + acc[4] + acc[5] + acc[6] + acc[7];
                }
            }
            pos = q;
        }
        for (int i = 0; i < len; ++i) { const float o = out.getNextValue(); ch[0][i] *= o; ch[1][i] *= o; }
    }
}

// ================================================================================ rooms
namespace
{
struct RoomKind { float ms[8]; float t0, t1, bright, move, diffuse, density; };
const RoomKind rooms[] {
    { { 9.1f, 11.7f, 13.9f, 17.3f, 19.9f, 22.7f, 26.3f, 29.9f }, 0.18f, 1.3f, 0.55f, 0.10f, 0.62f, 0.55f },     // room
    { { 41.3f, 47.9f, 53.1f, 59.7f, 67.3f, 73.9f, 83.1f, 91.7f }, 0.9f, 9.0f, 0.62f, 0.35f, 0.70f, 1.00f },     // hall
    { { 15.7f, 18.9f, 23.3f, 27.1f, 31.9f, 36.7f, 42.1f, 49.3f }, 0.5f, 5.0f, 0.90f, 0.20f, 0.74f, 0.80f },     // plate
    { { 31.1f, 33.7f, 37.9f, 41.9f, 35.3f, 39.7f, 43.1f, 46.7f }, 0.7f, 3.6f, 0.45f, 0.05f, 0.50f, 0.60f },     // spring
    { { 43.7f, 49.9f, 57.1f, 63.7f, 71.9f, 79.3f, 87.7f, 97.3f }, 2.0f, 12.0f, 0.70f, 0.40f, 0.72f, 1.00f } };  // shimmer
}

void RoomReverb::prepare (double sampleRate)
{
    sr = sampleRate;
    auto make = [this] (Line& l, double ms) { l.b.assign ((size_t) juce::nextPowerOfTwo ((int) (ms * 0.001 * sr) + 8), 0.0f); l.w = 0; };
    for (auto& t : tank) make (t, 170); for (auto& d : diff) for (auto& x : d) make (x, 24); for (auto& x : pre) make (x, 210); make (spring, 60); for (auto& x : shift) make (x, 120);
    reset();
}

void RoomReverb::reset()
{
    auto clear = [] (Line& l) { std::fill (l.b.begin(), l.b.end(), 0.0f); l.w = 0; };
    for (auto& t : tank) clear (t); for (auto& d : diff) for (auto& x : d) clear (x); for (auto& x : pre) clear (x); clear (spring); for (auto& x : shift) clear (x);
    std::fill (std::begin (damp), std::end (damp), 0.0f); std::fill (std::begin (low), std::end (low), 0.0f); std::fill (std::begin (ap), std::end (ap), 0.0f);
    shiftPh = lfo = hpL = hpR = springLp = 0; typeNow = -1; sizeNow = -1;
}

void RoomReverb::process (float* l, float* r, int n, const FxParams& p, float dryGain, float wetGain)
{
    const int kind = juce::jlimit (1, 5, p.reverbType) - 1;
    if (typeNow != kind) { reset(); typeNow = kind; sizeNow = p.reverbSize; }
    const auto& k = rooms[kind]; const float fsr = (float) sr;
    const float t60 = k.t0 * std::pow (k.t1 / k.t0, p.reverbSize), scale = 0.55f + 0.75f * p.reverbSize;
    float len[8], fb[8];
    const float bright = juce::jlimit (0.04f, 1.0f, k.bright * (1.25f - 1.1f * p.reverbDamp)), dc = 1 - std::exp (-kTwoPi * (700.0f + 13000.0f * bright * bright) / fsr);
    const float hp = 1 - std::exp (-kTwoPi * std::max (20.0f, p.reverbCut) / fsr), preD = p.reverbPre * 0.001f * fsr + 1.0f;
    static const float dms[4] { 3.7f, 5.9f, 9.1f, 13.7f };
    sizeNow += (p.reverbSize - sizeNow) * 0.05f; const float sc = 0.55f + 0.75f * sizeNow; juce::ignoreUnused (scale);
    for (int i = 0; i < 8; ++i) { len[i] = k.ms[i] * sc * 0.001f * fsr; fb[i] = std::pow (10.0f, -3.0f * len[i] / (t60 * fsr)); }
    const float lowCoef = 1 - std::exp (-kTwoPi * 45.0f / fsr), depth = k.move * 0.00035f * fsr;
    const float shSpan = 0.06f * fsr, wet = wetGain * (kind == 3 ? 1.35f : 1.0f);
    for (int i = 0; i < n; ++i)
    {
        lfo += 0.55f / fsr; if (lfo >= 1) lfo -= 1;
        float in[2] { l[i], r[i] };
        for (int c = 0; c < 2; ++c) { pre[c].push (in[c]); in[c] = preD > 1.5f ? pre[c].read (preD) : in[c]; }
        if (kind == 3)
        {
            // spring: low-passed, then dispersed by a long chain of allpasses, high notes arrive later than low ones
            float x = 0.5f * (in[0] + in[1]); springLp += (x - springLp) * (1 - std::exp (-kTwoPi * 4200.0f / fsr)); x = springLp;
            for (auto& z : ap) { const float y = -0.62f * x + z; z = x + 0.62f * y; x = y; }
            spring.push (x); in[0] = x + 0.5f * spring.at ((int) (0.019f * fsr)); in[1] = x - 0.5f * spring.at ((int) (0.023f * fsr));
        }
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 4; ++j)
            {
                auto& d = diff[c][j]; const float o = d.at ((int) (dms[j] * (c == 0 ? 1.0f : 1.13f) * k.density * 0.001f * fsr) + 1), y = o - k.diffuse * in[c];
                d.push (in[c] + k.diffuse * y); in[c] = y;
            }
        float t[8], sum = 0;
        for (int j = 0; j < 8; ++j)
        {
            const float m = depth > 0 ? depth * (1 + std::sin (kTwoPi * (lfo + 0.125f * (float) j))) : 0.0f;
            float x = tank[j].read (len[j] + m);
            damp[j] += (x - damp[j]) * dc; x = damp[j]; low[j] += (x - low[j]) * lowCoef; x -= low[j];
            t[j] = x * fb[j]; sum += t[j];
        }
        sum *= 0.25f;                                       // Householder mix: every line feeds every other, no energy is lost
        float wl = t[0] - t[2] + t[4] - t[6] + 0.6f * (t[1] - t[5]), wr = t[1] - t[3] + t[5] - t[7] + 0.6f * (t[2] - t[6]);
        float up[2] { 0, 0 };
        if (kind == 4)
        {
            // an octave up: two reading heads run through the line at double speed and take turns
            shift[0].push (t[0] + t[3]); shift[1].push (t[4] + t[7]);
            shiftPh += 1.0f / shSpan; if (shiftPh >= 1) shiftPh -= 1;
            for (int c = 0; c < 2; ++c)
                for (int h = 0; h < 2; ++h) { float q = shiftPh + 0.5f * (float) h; if (q >= 1) q -= 1; const float win = std::sin (3.14159265f * q); up[c] += win * win * shift[c].read (2.0f + (1 - q) * shSpan); }
        }
        for (int j = 0; j < 8; ++j) tank[j].push (t[j] - sum + in[j & 1] * 0.5f * ((j & 2) != 0 ? -1.0f : 1.0f) + up[j & 1] * 0.30f);
        hpL += (wl - hpL) * hp; hpR += (wr - hpR) * hp; wl -= hpL; wr -= hpR;
        l[i] = l[i] * dryGain + wl * wet; r[i] = r[i] * dryGain + wr * wet;
    }
}
} // namespace ef
