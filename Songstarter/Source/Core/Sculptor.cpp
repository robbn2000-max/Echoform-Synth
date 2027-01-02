#include "Sculptor.h"

namespace st
{
juce::StringArray SculptParams::waves() { return { "Sinus", "Dreieck", T ("Säge"), "Rechteck", "Puls", "Orgel", "Hohl", "Glas", "Metall", "Stimme" }; }

namespace
{
using Cx = std::complex<float>; constexpr int kHarm = 160;

// level and frequency ratio of partial h (from 1); f = its frequency, for waves with fixed resonances
struct Partial { float a, ratio; };
Partial partial (int wave, int h, float f0)
{
    const float n = (float) h;
    switch (wave)
    {
        case 0: return { h == 1 ? 1.0f : 0.0f, n };
        case 1: return { (h & 1) ? 1.0f / (n * n) : 0.0f, n };
        case 3: return { (h & 1) ? 1.0f / n : 0.0f, n };
        case 4: return { std::abs (std::sin (0.15f * juce::MathConstants<float>::pi * n)) / n * 2.0f, n };
        case 5: { static const float d[9] { 0, 1, 0.8f, 0.55f, 0.6f, 0, 0.35f, 0, 0.4f }; return { h <= 8 ? d[h] : (h == 10 || h == 12 || h == 16 ? 0.12f : 0.0f), n }; }
        case 6: return { (h & 1) ? std::pow (n, -1.5f) : 0.06f / n, n };
        case 7: { static const float r[9] { 0, 1, 2.01f, 3.02f, 4.97f, 6.8f, 8.9f, 11.2f, 13.9f }, a[9] { 0, 1, 0.25f, 0.5f, 0.33f, 0.2f, 0.16f, 0.1f, 0.07f }; return h <= 8 ? Partial { a[h], r[h] } : Partial { 0, n }; }
        case 8: return { std::pow (n, -0.75f) * (h % 3 == 0 ? 0.5f : 1.0f), n * std::sqrt (1.0f + 0.0035f * n * n) };
        case 9: { const float f = f0 * n; auto form = [f] (float c, float w, float g) { const float d = (f - c) / w; return g / (1.0f + d * d); }; return { (form (730, 110, 1.0f) + form (1090, 130, 0.6f) + form (2440, 190, 0.3f) + form (3300, 260, 0.12f) + 0.10f / n), n }; }
        default: return { 1.0f / n, n };
    }
}

inline float fastSin (float x)      // x in turns, any size
{
    x -= std::floor (x + 0.5f); const float y = 8.0f * x - 16.0f * x * std::abs (x); return y * (0.775f + 0.225f * std::abs (y));
}

void smoothLog (const float* mag, float* env, int bins, double hz)      // spectral envelope: average of the level in a window that widens with the frequency
{
    static thread_local std::vector<double> sum; sum.resize ((size_t) bins + 1); sum[0] = 0; for (int k = 0; k < bins; ++k) sum[(size_t) k + 1] = sum[(size_t) k] + (double) mag[k] * mag[k];
    for (int k = 0; k < bins; ++k) { const int w = (int) ((170.0 + 0.10 * k * hz) / hz); const int a = std::max (0, k - w), b = std::min (bins, k + w + 1); env[k] = (float) std::sqrt ((sum[(size_t) b] - sum[(size_t) a]) / (b - a)) + 1e-7f; }
}

struct Track { Note note; int first = 0, frames = 0; std::vector<float> f0; std::vector<float> amp; };      // amp: frames x kHarm

// follows the partials of one note through the spectrogram
Track follow (const Note& n, const std::vector<float>& mag, const std::vector<float>& freq, int frames, const Stft& st, double sr, const std::vector<float>& claims)
{
    Track t; t.note = n; t.first = juce::jlimit (0, frames - 1, st.frameAt ((int) (n.start * sr))); const int last = juce::jlimit (t.first + 1, frames, st.frameAt ((int) (n.end * sr)) + 2 + (int) (0.06 * sr / st.hop)); t.frames = last - t.first;
    const double hz = sr / st.size; const float nominal = 440.0f * std::pow (2.0f, ((float) n.pitch - 69) / 12); t.f0.assign ((size_t) t.frames, nominal); t.amp.assign ((size_t) (t.frames * kHarm), 0.0f);
    for (int i = 0; i < t.frames; ++i)
    {
        const auto* m = &mag[(size_t) ((t.first + i) * st.bins)]; const auto* q = &freq[(size_t) ((t.first + i) * st.bins)];
        double fw = 0, fs = 0;                                         // the tuning, from the strongest of the lower partials
        for (int h = 1; h <= 6; ++h) { const double f = nominal * h; const int a = std::max (1, (int) std::floor (f * 0.975 / hz)), b = std::min (st.bins - 2, (int) std::ceil (f * 1.025 / hz)); int k = a; for (int j = a; j <= b; ++j) if (m[j] > m[k]) k = j; const double r = q[k] / f; if (std::abs (r - 1) < 0.03) { const double w = (double) m[k] * m[k]; fw += w; fs += w * r; } }
        if (fw > 0) t.f0[(size_t) i] = (float) (nominal * fs / fw);
    }
    { auto c = t.f0; for (int i = 0; i < t.frames; ++i) { float w[5]; for (int j = 0; j < 5; ++j) w[j] = c[(size_t) juce::jlimit (0, t.frames - 1, i + j - 2)]; std::sort (w, w + 5); t.f0[(size_t) i] = w[2]; } }
    for (int i = 0; i < t.frames; ++i) for (int h = 1; h <= kHarm; ++h)
    {
        const double f = t.f0[(size_t) i] * h; if (f > sr * 0.45) break; const int k = (int) std::lround (f / hz); float v = 0; for (int j = std::max (0, k - 1); j <= std::min (st.bins - 1, k + 1); ++j) v = std::max (v, mag[(size_t) ((t.first + i) * st.bins + j)]);
        const float c = claims[(size_t) ((t.first + i) * st.bins + std::min (st.bins - 1, k))]; t.amp[(size_t) (i * kHarm + h - 1)] = v / std::max (1.0f, c) * 4.0f / (float) st.size;      // amplitude of a sine under a Hann window
    }
    // the analysis window smears the beginning: take the first clean value and hold it back to the attack
    const int clean = std::min (t.frames - 1, st.lead); for (int i = 0; i < clean; ++i) for (int h = 0; h < kHarm; ++h) t.amp[(size_t) (i * kHarm + h)] = std::max (t.amp[(size_t) (i * kHarm + h)], t.amp[(size_t) (clean * kHarm + h)]);
    return t;
}

void play (const Track& t, const Stft& st, double sr, const SculptParams& p, float* l, float* r, int n, int offset)
{
    const int start = (int) (t.note.start * sr) + offset, stop = std::min (n, std::max (start + 64, (int) (t.note.end * sr) + offset + (int) (0.05 * sr))); if (start >= n) return;
    const int voices = p.unison > 0.001f ? 5 : 1; const float shift = std::exp2 ((float) p.octave); constexpr int bs = 64;
    std::vector<float> ph ((size_t) (voices * kHarm)), am ((size_t) kHarm, 0.0f), to ((size_t) kHarm), inc ((size_t) kHarm), st2 ((size_t) kHarm); juce::Random rnd (t.note.pitch * 7919 + start);
    for (auto& x : ph) x = voices > 1 ? rnd.nextFloat() : 0.0f;
    const float mono = voices > 1 ? 1 - 0.55f * p.unison : 1.0f; bool first = true; float sl[bs], sr2[bs];
    for (int pos = start; pos < stop; pos += bs)
    {
        const int len = std::min (bs, stop - pos); const float fp = juce::jlimit (0.0f, (float) t.frames - 1.001f, (float) (pos + len - offset) / (float) st.hop + (float) st.lead - (float) t.first); const int i0 = (int) fp; const float u = fp - (float) i0;
        const auto *a = &t.amp[(size_t) (i0 * kHarm)], *b = &t.amp[(size_t) (std::min (t.frames - 1, i0 + 1) * kHarm)]; const float f0 = (t.f0[(size_t) i0] * (1 - u) + t.f0[(size_t) std::min (t.frames - 1, i0 + 1)] * u) * shift;
        float e = 0, we = 0; Partial w[kHarm]; for (int h = 0; h < kHarm; ++h) { to[(size_t) h] = a[h] * (1 - u) + b[h] * u; e += to[(size_t) h] * to[(size_t) h]; w[h] = partial (p.wave, h + 1, f0); if (f0 * w[h].ratio > sr * 0.45) w[h].a = 0; we += w[h].a * w[h].a; }
        const float level = std::sqrt (e), ws = level / std::sqrt (we + 1e-12f); float sum = 1e-12f;
        for (int h = 0; h < kHarm; ++h)                                 // on a logarithmic scale between the waveform and the overtones of the recording
        {
            const float x = w[h].a * ws, y = to[(size_t) h], fl = level * 1.0e-4f + 1e-9f; float v = p.character <= 0.001f ? x : p.character >= 0.999f ? y : std::exp ((1 - p.character) * std::log (x + fl) + p.character * std::log (y + fl)) - fl; if (f0 * w[h].ratio > sr * 0.45) v = 0; to[(size_t) h] = std::max (0.0f, v); sum += v * v;
        }
        const float fix = level / std::sqrt (sum), end = pos + len > stop - (int) (0.045 * sr) ? std::max (0.0f, (float) (stop - pos - len) / (float) (0.045 * sr)) : 1.0f;
        for (int h = 0; h < kHarm; ++h) { to[(size_t) h] *= fix * end; if (first) am[(size_t) h] = 0; st2[(size_t) h] = (to[(size_t) h] - am[(size_t) h]) / (float) len; inc[(size_t) h] = f0 * (p.character > 0.999f ? (float) (h + 1) : w[h].ratio) / (float) sr; }
        first = false;
        for (int v = 0; v < voices; ++v)
        {
            const float d = voices > 1 ? ((float) v - 2) / 2 : 0, det = std::exp2 (d * p.unison * 0.28f / 12), g = voices > 1 ? (v == 2 ? mono : p.unison * 0.5f) : 1.0f, gl = g * std::min (1.0f, 1 - d * 0.9f), gr = g * std::min (1.0f, 1 + d * 0.9f);
            std::fill (sl, sl + len, 0.0f);
            for (int h = 0; h < kHarm; ++h)
            {
                float A = am[(size_t) h]; const float s = st2[(size_t) h], di = inc[(size_t) h] * det; auto& q = ph[(size_t) (v * kHarm + h)]; if (std::max (A, to[(size_t) h]) < 2e-6f) { q += di * (float) len; q -= std::floor (q); continue; }
                const float q0 = q; for (int i = 0; i < len; ++i) sl[i] += (A + s * (float) i) * fastSin (q0 + di * (float) i); q += di * (float) len; q -= std::floor (q);
            }
            for (int i = 0; i < len; ++i) { const int at = pos + i; if (at >= 0) { l[at] += sl[i] * gl; r[at] += sl[i] * gr; } }
        }
        juce::ignoreUnused (sr2); am = to;
    }
}
}

Buffer sculpt (const Buffer& in, double sr, const std::vector<Note>& notes, const SculptParams& p, bool loop, bool lowMaterial, const std::atomic<bool>* cancel)
{
    const int n0 = in.getNumSamples(); if (p.neutral() || n0 < 1024) return in; auto stop = [cancel] { return cancel != nullptr && cancel->load(); };
    Stft st (sr > 64000 ? (lowMaterial ? 14 : 13) : (lowMaterial ? 13 : 12), 8); const int pad = loop ? std::min (n0, st.size * 2) : 0, n = n0 + 2 * pad, ch = std::min (2, in.getNumChannels()), fr = st.frames (n), bins = st.bins; const double hz = sr / st.size;
    Buffer x (2, n); for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) x.setSample (c, i, in.getSample (std::min (c, ch - 1), loop ? ((i - pad) % n0 + n0) % n0 : i));
    std::vector<Cx> spec[2]; const size_t cells = (size_t) fr * (size_t) bins; std::vector<float> mag (cells), freq (cells), side; for (auto& s : spec) s.resize (cells);
    for (int c = 0; c < 2; ++c) { if (c == 1 && ch == 1) { spec[1] = spec[0]; break; } for (int f = 0; f < fr; ++f) st.forward (x.getReadPointer (c), n, f, &spec[c][(size_t) f * (size_t) bins]); if (stop()) return in; }
    const float adv = juce::MathConstants<float>::twoPi * (float) st.hop / (float) st.size;
    for (int f = 0; f < fr; ++f) for (int k = 0; k < bins; ++k)
    {
        const size_t i = (size_t) f * (size_t) bins + (size_t) k; mag[i] = std::sqrt (0.5f * (std::norm (spec[0][i]) + std::norm (spec[1][i])));
        float fq = (float) (k * hz); if (f > 0) { const auto a = spec[0][i] + spec[1][i], b = spec[0][i - (size_t) bins] + spec[1][i - (size_t) bins]; float d = std::arg (a * std::conj (b)) - adv * (float) k; d -= juce::MathConstants<float>::twoPi * std::round (d / juce::MathConstants<float>::twoPi); fq = (float) ((k + d / adv) * hz); } freq[i] = fq;      // true frequency from the turn of the phase
    }
    // tone runs along time, attacks run across frequency: compare the medians of both directions
    std::vector<float> tone (cells), hit (cells);
    {
        const int ht = 9, hf = std::max (8, (int) (190 / hz)); std::vector<float> w ((size_t) std::max (2 * ht + 1, 2 * hf + 1)); std::vector<float> H (cells);
        for (int f = 0; f < fr; ++f) { if (stop()) return in; for (int k = 0; k < bins; ++k) { int c = 0; for (int j = std::max (0, f - ht); j <= std::min (fr - 1, f + ht); j += 2) w[(size_t) c++] = mag[(size_t) j * (size_t) bins + (size_t) k]; std::nth_element (w.begin(), w.begin() + c / 2, w.begin() + c); H[(size_t) f * (size_t) bins + (size_t) k] = w[(size_t) c / 2]; } }
        const int step = std::max (1, hf / 8); for (int f = 0; f < fr; ++f) { if (stop()) return in; for (int k = 0; k < bins; ++k) { int c = 0; for (int j = std::max (0, k - hf); j <= std::min (bins - 1, k + hf); j += step) w[(size_t) c++] = mag[(size_t) f * (size_t) bins + (size_t) j]; std::nth_element (w.begin(), w.begin() + c / 2, w.begin() + c); const float P = w[(size_t) c / 2], h = H[(size_t) f * (size_t) bins + (size_t) k], a = h * h / (h * h + P * P + 1e-20f), mixd = std::min (a, 1 - a); const size_t i = (size_t) f * (size_t) bins + (size_t) k; tone[i] = a - mixd; hit[i] = 1 - a - mixd; } }      // the rest, 2 * mixd, is noise
    }
    // fast runs: notes that short are not certain, and oscillators on top of them only blur. There the recording stays in front
    std::vector<float> trust ((size_t) fr, 1.0f); if (p.needsNotes() && ! lowMaterial)
    {
        std::vector<double> on; { std::vector<double> t; for (auto& q : notes) t.push_back (q.start); std::sort (t.begin(), t.end()); for (double v : t) if (on.empty() || v - on.back() > 0.045) on.push_back (v); } const double len = n0 / sr;
        for (int f = 0; f < fr; ++f) { const double t = (st.centre (f) - pad) / sr; int c = 0; for (double v : on) for (int k = loop ? -1 : 0; k <= (loop ? 1 : 0); ++k) c += std::abs (v + k * len - t) < 0.5; trust[(size_t) f] = juce::jlimit (0.2f, 1.0f, 1 - 0.27f * ((float) c - 3)); }
        const int w = std::max (1, (int) (0.12 * sr / st.hop)); auto s = trust; for (int f = 0; f < fr; ++f) { float sum = 0; int m = 0; for (int j = std::max (0, f - w); j <= std::min (fr - 1, f + w); ++j, ++m) sum += s[(size_t) j]; trust[(size_t) f] = sum / (float) m; }
    }
    Buffer synth (2, n); synth.clear(); const bool oscillators = p.needsNotes() && ! notes.empty();
    if (oscillators)
    {
        std::vector<Note> ns; for (int k = loop ? -1 : 0; k <= (loop ? 1 : 0); ++k) for (auto q : notes) { q.start += k * n0 / sr; q.end += k * n0 / sr; if (q.end > -pad / sr && q.start < (n0 + pad) / sr) ns.push_back (q); }
        const double off = pad / sr; for (auto& q : ns) { q.start += off; q.end += off; if (q.start < 0) q.start = 0; }
        std::vector<float> claims (cells, 0.0f);                          // overtones that two notes share are split between them
        for (auto& q : ns) { const double f0 = 440 * std::pow (2.0, (q.pitch - 69) / 12.0); for (int f = std::max (0, st.frameAt ((int) (q.start * sr))); f < std::min (fr, st.frameAt ((int) (q.end * sr)) + 1); ++f) for (int h = 1; h <= kHarm && f0 * h < sr * 0.45; ++h) { const int k = (int) std::lround (f0 * h / hz); for (int j = std::max (0, k - 1); j <= std::min (bins - 1, k + 1); ++j) claims[(size_t) f * (size_t) bins + (size_t) j] += 1; } }
        SculptParams only = p; for (auto& q : ns) { if (stop()) return in; if (p.rebuild >= 0.001f) play (follow (q, mag, freq, fr, st, sr, claims), st, sr, only, synth.getWritePointer (0), synth.getWritePointer (1), n, 0); }
        for (int i = 0; i < n; ++i) { const float pos = juce::jlimit (0.0f, (float) fr - 1.001f, (float) i / (float) st.hop + (float) st.lead); const int k = (int) pos; const float u = trust[(size_t) k] + (trust[(size_t) k + 1] - trust[(size_t) k]) * (pos - (float) k), g = std::sin (std::min (1.0f, p.rebuild) * u * juce::MathConstants<float>::halfPi); for (int c = 0; c < 2; ++c) synth.getWritePointer (c)[i] *= g; }
        if (p.sub > 0.001f)
        {
            SculptParams s = p; s.wave = 0; s.character = 0; s.octave = -1; s.unison = 0; Buffer low (2, n); low.clear();
            for (auto& q : ns) { bool lowest = true; for (auto& o : ns) lowest = lowest && ! (o.pitch < q.pitch && o.start < q.end - 0.05 && o.end > q.start + 0.05); if (lowest) play (follow (q, mag, freq, fr, st, sr, claims), st, sr, s, low.getWritePointer (0), low.getWritePointer (1), n, 0); }
            for (int c = 0; c < 2; ++c) synth.addFrom (c, 0, low, c, 0, n, p.sub);
        }
    }
    // the recording's own part
    const float gn = p.noise >= 0 ? 1 + 2 * p.noise : (1 + p.noise) * (1 + p.noise), gh = p.attack >= 0 ? 1 + 2.2f * p.attack : (1 + p.attack) * (1 + p.attack), alpha = std::pow (2.0f, p.body / 12);
    std::vector<float> env ((size_t) bins), avg (p.smear > 0.001f ? mag : std::vector<float>()), g ((size_t) bins); juce::Random rnd (99);
    if (! avg.empty())
    {
        const float k = std::exp (-1.0f / (1.0f + p.smear * p.smear * 90.0f)); for (int pass = 0; pass < 2; ++pass) for (int f = 1; f < fr; ++f) for (int b = 0; b < bins; ++b) { const size_t i = (size_t) f * (size_t) bins + (size_t) b; if (pass == 0) avg[i] = avg[i] * (1 - k) + avg[i - (size_t) bins] * k; else { const size_t j = (size_t) (fr - 1 - f) * (size_t) bins + (size_t) b; avg[j] = avg[j] * (1 - k) + avg[j + (size_t) bins] * k; } }
    }
    std::vector<float> phase (avg.empty() ? 0 : (size_t) bins, 0.0f); for (auto& q : phase) q = rnd.nextFloat() * juce::MathConstants<float>::twoPi;
    Buffer out (2, n); out.clear(); std::vector<Cx> y ((size_t) bins);
    for (int f = 0; f < fr; ++f)
    {
        if (stop()) return in; const float keep = oscillators ? std::cos (std::min (1.0f, p.rebuild) * trust[(size_t) f] * juce::MathConstants<float>::halfPi) : 1.0f; const size_t at = (size_t) f * (size_t) bins; smoothLog (&mag[at], env.data(), bins, hz);
        for (int k = 0; k < bins; ++k)
        {
            float s = 1; if (std::abs (p.bright) > 0.001f) s *= std::pow (juce::jlimit (0.06f, 12.0f, (float) (k * hz + 20) / 900.0f), p.bright * 0.75f);
            if (std::abs (p.body) > 0.01f) { const float pos = (float) k / alpha; const int j = std::min (bins - 2, (int) pos); const float e = pos < (float) bins - 1 ? env[(size_t) j] + (env[(size_t) j + 1] - env[(size_t) j]) * (pos - (float) j) : 1e-7f; s *= juce::jlimit (0.03f, 20.0f, e / env[(size_t) k]); }
            g[(size_t) k] = s;
        }
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < bins; ++k)
            {
                const size_t i = at + (size_t) k; const float t = tone[i], h = hit[i], r = 1 - t - h; Cx v = spec[c][i];
                if (! avg.empty())
                {
                    // sustained part from the averaged level, with a phase that runs on at the true frequency
                    if (c == 0) phase[(size_t) k] = std::fmod (phase[(size_t) k] + freq[i] / (float) hz * adv, juce::MathConstants<float>::twoPi);
                    const float w = std::min (1.0f, p.smear * 1.5f), bal = std::abs (v) / (mag[i] + 1e-9f); v = v * (1 - w) + std::polar (avg[i] * std::min (1.42f, bal), phase[(size_t) k] + (c == 1 ? std::arg (spec[1][i] * std::conj (spec[0][i])) : 0.0f)) * w;
                }
                y[(size_t) k] = v * (t * keep * g[(size_t) k] + r * gn * g[(size_t) k] + h * gh * (p.smear > 0.001f ? 1 - 0.8f * p.smear : 1.0f));
            }
            st.inverseAdd (y.data(), f, out.getWritePointer (c), n);
        }
    }
    Buffer res (2, n0); for (int c = 0; c < 2; ++c) for (int i = 0; i < n0; ++i) res.setSample (c, i, out.getSample (c, i + pad) + synth.getSample (c, i + pad));
    // the same loudness as before: changes of character should not be mistaken for changes of level
    double a = 0, b = 0; for (int c = 0; c < 2; ++c) { const double u = in.getRMSLevel (std::min (c, ch - 1), 0, n0), v = res.getRMSLevel (c, 0, n0); a += u * u; b += v * v; } if (b > 0 && a > 0) res.applyGain ((float) juce::jlimit (0.1, 8.0, std::sqrt (a / b)));
    return res;
}
} // namespace st
