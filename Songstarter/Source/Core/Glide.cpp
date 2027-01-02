#include "Glide.h"

namespace st
{
namespace
{
using Cx = std::complex<float>; constexpr double tau = 6.283185307179586;

struct Sinc      // windowed sinc, 24 taps, for reading between the samples
{
    static constexpr int taps = 24, steps = 512; std::vector<float> t;
    Sinc() : t ((size_t) (taps * (steps + 1)))
    {
        auto bessel = [] (double x) { double s = 1, q = 1; for (int k = 1; k < 30; ++k) { q *= x * x / (4.0 * k * k); s += q; } return s; }; const double b0 = bessel (8.5);
        for (int s = 0; s <= steps; ++s) for (int i = 0; i < taps; ++i) { const double x = i - taps / 2 + 1 - (double) s / steps, u = x / (taps / 2.0), w = std::abs (u) < 1 ? bessel (8.5 * std::sqrt (1 - u * u)) / b0 : 0; t[(size_t) (s * taps + i)] = (float) (w * (std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x))); }
    }
    float read (const float* x, int n, double pos) const
    {
        const double fl = std::floor (pos); const int k = (int) fl; const double f = (pos - fl) * steps; const int s = (int) f; const float u = (float) (f - s); const float *a = &t[(size_t) (s * taps)], *b = a + taps; float y = 0;
        for (int i = 0; i < taps; ++i) { const int j = k - taps / 2 + 1 + i; if (j >= 0 && j < n) y += x[j] * (a[i] + (b[i] - a[i]) * u); } return y;
    }
};
const Sinc& sinc() { static const Sinc s; return s; }

float waveLevel (int wave, int h, float f)      // overtone h of the chosen waveform, always in tune here
{
    const float n = (float) h;
    switch (wave)
    {
        case 0: return h == 1 ? 1.0f : 0.0f;
        case 1: return (h & 1) ? 1.0f / (n * n) : 0.0f;
        case 3: return (h & 1) ? 1.0f / n : 0.0f;
        case 4: return std::abs (std::sin (0.15f * juce::MathConstants<float>::pi * n)) / n * 2.0f;
        case 5: { static const float d[9] { 0, 1, 0.8f, 0.55f, 0.6f, 0, 0.35f, 0, 0.4f }; return h <= 8 ? d[h] : (h == 10 || h == 12 || h == 16) ? 0.12f : 0.0f; }
        case 6: return (h & 1) ? std::pow (n, -1.5f) : 0.06f / n;
        case 7: { static const float a[15] { 0, 1, 0.25f, 0.5f, 0, 0.33f, 0, 0.2f, 0, 0.16f, 0, 0.1f, 0, 0, 0.07f }; return h <= 14 ? a[h] : 0.0f; }
        case 8: return std::pow (n, -0.75f) * (h % 3 == 0 ? 0.5f : 1.0f);
        case 9: { auto form = [f] (float c, float w, float g) { const float d = (f - c) / w; return g / (1 + d * d); }; return form (730, 110, 1.0f) + form (1090, 130, 0.6f) + form (2440, 190, 0.3f) + form (3300, 260, 0.12f) + 0.10f / n; }
        default: return 1.0f / n;
    }
}
}

GlideTrack trackGlide (const Buffer& in, double sr, bool loop, const std::atomic<bool>* cancel)
{
    GlideTrack g; const int n0 = in.getNumSamples(); if (n0 < (int) (0.2 * sr)) return g; auto mono = toMono (in); const double step = std::max (1.0, sr / 6000.0); const auto x = resampleMono (mono, step); const double r = sr / step; const int n = (int) x.size();
    constexpr double lowest = 26, highest = 620; const int lagLo = (int) (r / highest), lagHi = (int) (r / lowest) + 2, W = (int) (0.05 * r), frames = std::max (2, (int) (n0 / sr / g.hop) + 1); constexpr int keep = 8;
    struct Cand { float lag = 0, score = 0; }; std::vector<Cand> c ((size_t) (frames * keep)); std::vector<float> lev ((size_t) frames); auto at = [&] (int i) { return loop ? x[(size_t) (((i % n) + n) % n)] : i >= 0 && i < n ? x[(size_t) i] : 0.0f; };
    std::vector<float> w ((size_t) (W + lagHi)), nc ((size_t) lagHi + 2);
    for (int f = 0; f < frames; ++f)
    {
        if (cancel != nullptr && cancel->load()) return g; const int mid = (int) (f * g.hop * r);
        // both halves of the comparison lie around the middle, so the answer belongs to this moment even while the pitch moves
        float peak = 0; for (int L = lagLo; L <= lagHi; ++L)
        {
            const int span = std::max (W / 3, std::min (W, L + L / 4)), a0 = mid - (span + L) / 2; double ab = 0, aa = 1e-9, bb = 1e-9; const int inc = span > 200 ? 2 : 1;
            if (a0 >= 0 && a0 + span + L < n) { const float* p = &x[(size_t) a0]; const float* q = p + L; float s1 = 0, s2 = 0, s3 = 0; for (int i = 0; i < span; i += inc) { s1 += p[i] * q[i]; s2 += p[i] * p[i]; s3 += q[i] * q[i]; } ab = s1; aa += s2; bb += s3; }
            else for (int i = 0; i < span; i += inc) { const double u = at (a0 + i), v = at (a0 + i + L); ab += u * v; aa += u * u; bb += v * v; }
            nc[(size_t) L] = (float) (ab / std::sqrt (aa * bb)); peak = std::max (peak, nc[(size_t) L]); if (L == lagHi) lev[(size_t) f] = (float) std::sqrt ((aa + bb) / (2 * span / inc));
        }
        auto* out = &c[(size_t) (f * keep)]; int k = 0; for (int L = lagLo + 1; L < lagHi; ++L) if (nc[(size_t) L] > nc[(size_t) L - 1] && nc[(size_t) L] >= nc[(size_t) L + 1] && nc[(size_t) L] > 0.3f)
        {
            const float a = nc[(size_t) L - 1], b = nc[(size_t) L], d = nc[(size_t) L + 1], den = a - 2 * b + d, off = std::abs (den) > 1e-9f ? 0.5f * (a - d) / den : 0; Cand q { (float) L + off, b - 0.10f * (float) L / (float) lagHi };      // of equal matches the shortest period is the pitch
            if (k < keep) out[k++] = q; else { int lo = 0; for (int i = 1; i < keep; ++i) if (out[i].score < out[lo].score) lo = i; if (out[lo].score < q.score) out[lo] = q; }
        }
        if (k == 0) out[0] = { (float) lagHi, 0.0f };
    }
    float top = 0; for (float v : lev) top = std::max (top, v); if (top < 1e-5f) return g;
    // the path through all moments that matches best without jumping
    std::vector<float> cost ((size_t) (frames * keep), -1e9f); std::vector<int> from ((size_t) (frames * keep), 0);
    for (int f = 0; f < frames; ++f) { const float weight = juce::jlimit (0.02f, 1.0f, lev[(size_t) f] / top * 4); for (int j = 0; j < keep; ++j) { const auto& q = c[(size_t) (f * keep + j)]; if (q.lag <= 0) continue; float best = f == 0 ? 0.0f : -1e9f; int who = 0; if (f > 0) for (int i = 0; i < keep; ++i) { const auto& p = c[(size_t) ((f - 1) * keep + i)]; if (p.lag <= 0) continue; const float d = std::abs (std::log2 (q.lag / p.lag)), v = cost[(size_t) ((f - 1) * keep + i)] - std::min (1.2f, d * 5.0f) * (0.2f + 0.8f * weight); if (v > best) { best = v; who = i; } } cost[(size_t) (f * keep + j)] = best + q.score * weight; from[(size_t) (f * keep + j)] = who; } }
    int j = 0; for (int i = 1; i < keep; ++i) if (c[(size_t) ((frames - 1) * keep + i)].lag > 0 && cost[(size_t) ((frames - 1) * keep + i)] > cost[(size_t) ((frames - 1) * keep + j)]) j = i;
    g.f0.assign ((size_t) frames, 0.0f); double sure = 0, all = 0; for (int f = frames - 1; f >= 0; --f) { const auto& q = c[(size_t) (f * keep + j)]; g.f0[(size_t) f] = (float) (r / q.lag); const double e = lev[(size_t) f] * lev[(size_t) f]; all += e; sure += e * juce::jlimit (0.0f, 1.0f, q.score + 0.05f); j = from[(size_t) (f * keep + j)]; } g.sure = (float) (sure / std::max (1e-12, all));
    for (int f = 1; f < frames; ++f) if (lev[(size_t) f] < top * 0.01f) g.f0[(size_t) f] = g.f0[(size_t) f - 1];      // silence has no pitch of its own
    { auto q = g.f0; for (int f = 2; f + 2 < frames; ++f) { float v[5]; for (int i = 0; i < 5; ++i) v[i] = q[(size_t) (f + i - 2)]; std::sort (v, v + 5); g.f0[(size_t) f] = v[2]; } }
    // a glide leads from one held note to another without a new stroke; the drop at the start of an 808 is none
    auto semi = [&] (int f) { return 12 * std::log2 (g.f0[(size_t) juce::jlimit (0, frames - 1, f)]); }; auto held = [&] (int a, int b) { if (a < 0 || b >= frames) return false; float lo = 1e9f, hi = -1e9f; for (int f = a; f <= b; ++f) { lo = std::min (lo, semi (f)); hi = std::max (hi, semi (f)); if (lev[(size_t) f] < top * 0.08f) return false; } return hi - lo < 0.5f; };
    for (int f = 12; f + 12 < frames; ++f)
    {
        if (std::abs (semi (f + 1) - semi (f)) < 0.05f || ! held (f - 12, f)) continue; int e = f + 1; while (e + 4 < frames && e - f < 80 && std::abs (semi (e + 4) - semi (e)) >= 0.12f && std::abs (semi (e + 1) - semi (e)) < 2.5f) ++e;
        if (std::abs (semi (e) - semi (f)) > 0.8f && e - f >= 5 && held (e, e + 12)) { float was = 0, now = 0; for (int i = 1; i < 8; ++i) { was = std::max (was, lev[(size_t) (f - i)]); now = std::max (now, lev[(size_t) (e + i)]); } if (now < was * 1.8f) ++g.glides; } f = e;
    }
    return g;
}

bool sculptGlide (const Buffer& in, double sr, const SculptParams& p, bool loop, const std::vector<double>& strokes, Buffer& out, const std::atomic<bool>* cancel)
{
    auto stop = [cancel] { return cancel != nullptr && cancel->load(); }; const int n0 = in.getNumSamples(); auto g = trackGlide (in, sr, loop, cancel); if (g.f0.empty() || g.sure < 0.72f) return false;
    // ---- the time axis: turns of the fundamental at every sample, with some of the loop on both sides
    const int pad = (int) (0.25 * sr), n = n0 + 2 * pad, ch = std::min (2, in.getNumChannels()), frames = (int) g.f0.size(); std::vector<float> x[2]; for (int c = 0; c < ch; ++c) { x[c].resize ((size_t) n); for (int i = 0; i < n; ++i) { const int k = i - pad; x[c][(size_t) i] = loop ? in.getSample (c, ((k % n0) + n0) % n0) : k >= 0 && k < n0 ? in.getSample (c, k) : 0.0f; } }
    std::vector<double> hz ((size_t) n), turn ((size_t) n + 1); for (int i = 0; i < n; ++i) { double t = (i - pad) / sr / g.hop; if (loop) { const double whole = n0 / sr / g.hop; t = std::fmod (t + whole * 4, whole); } t = juce::jlimit (0.0, frames - 1.001, t); const int k = (int) t; hz[(size_t) i] = g.f0[(size_t) k] + (g.f0[(size_t) k + 1] - g.f0[(size_t) k]) * (t - k); }
    double low = 1e9; for (double v : hz) low = std::min (low, v); int order = 9; while ((1 << order) < sr / low * 1.05 && order < 12) ++order; const int P = 1 << order; juce::dsp::FFT big (order + 1); std::vector<float> win ((size_t) (2 * P)); for (int i = 0; i < 2 * P; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (tau * i / (2 * P))) / (float) P;
    const int H = P / 2 - 1; std::vector<double> where; int F = 0; std::vector<Cx> C[2]; std::vector<Cx> buf ((size_t) (2 * P)), spec ((size_t) (2 * P)); std::vector<double> when;
    auto axis = [&] { turn[0] = 0; for (int i = 0; i < n; ++i) turn[(size_t) i + 1] = turn[(size_t) i] + hz[(size_t) i] / sr; F = (int) std::floor (turn[(size_t) n] * 2) + 1; where.assign ((size_t) ((F + 4) * P / 2), 0.0); int i = 0; for (size_t k = 0; k < where.size(); ++k) { const double t = (double) k / P - 1; if (t <= 0) { where[k] = t * sr / hz[0]; continue; } while (i < n - 1 && turn[(size_t) i + 1] < t) ++i; where[k] = i + (t - turn[(size_t) i]) * sr / hz[(size_t) i]; } };      // where: the sample at each place of the new axis, which begins one turn early
    auto measure = [&] (int c, int top) { C[c].assign ((size_t) (F * (top + 1)), Cx()); std::vector<float> y (where.size()); for (size_t k = 0; k < y.size(); ++k) y[k] = sinc().read (x[c].data(), n, where[k]); for (int f = 0; f < F; ++f) { const float* q = &y[(size_t) (f * P / 2)]; for (int i = 0; i < 2 * P; ++i) buf[(size_t) i] = q[i] * win[(size_t) i]; big.perform (buf.data(), spec.data(), false); for (int h = 1; h <= top; ++h) C[c][(size_t) (f * (top + 1) + h)] = spec[(size_t) (2 * h)] * ((h & f & 1) ? -2.0f : 2.0f); } };      // a Hann window two periods long is blind for all overtones but the one it looks at
    // the turn of the overtones from one half period to the next says how far the pitch is still off
    for (int pass = 0; pass < 3; ++pass)
    {
        axis(); if (stop()) return false; const int top = 2 << pass; measure (0, top); if (ch == 2) measure (1, top); std::vector<double> fix ((size_t) F, 0.0), sure ((size_t) F, 0.0); double most = 0;
        for (int f = 0; f + 1 < F; ++f) { double s = 0, w = 0; for (int c = 0; c < ch; ++c) for (int h = 1; h <= top; ++h) { const auto a = C[c][(size_t) (f * (top + 1) + h)], b = C[c][(size_t) ((f + 1) * (top + 1) + h)]; const auto q = b * std::conj (a); const double e = std::abs (q); s += e * std::arg (q) / tau / h * 2; w += e; } fix[(size_t) f] = w > 0 ? s / w : 0; sure[(size_t) f] = w; most = std::max (most, w); }
        for (int f = 0; f < F; ++f) if (sure[(size_t) f] < most * 1e-4 || std::abs (fix[(size_t) f]) > 0.12) fix[(size_t) f] = 0;
        std::vector<double> nice (fix.size()); for (int f = 0; f < F; ++f) { double v[3]; for (int i = 0; i < 3; ++i) v[i] = fix[(size_t) juce::jlimit (0, F - 1, f + i - 1)]; std::sort (v, v + 3); nice[(size_t) f] = v[1]; }
        for (int i = 0; i < n; ++i) { const double t = juce::jlimit (0.0, F - 1.001, turn[(size_t) i] * 2 - 0.5); const int k = (int) t; hz[(size_t) i] *= 1 + nice[(size_t) k] + (nice[(size_t) k + 1] - nice[(size_t) k]) * (t - k); }
    }
    axis(); const int S = H + 1; for (int c = 0; c < ch; ++c) { if (stop()) return false; measure (c, H); }
    std::vector<float> fund ((size_t) F); for (int f = 0; f < F; ++f) { const double pos = where[(size_t) ((f + 2) * P / 2)]; fund[(size_t) f] = (float) hz[(size_t) juce::jlimit (0, n - 1, (int) pos)]; }
    // ---- strokes: nothing of a new note may sound before it begins
    struct Part { double a = 0, b = 0; int first = 0, last = 0; }; std::vector<double> cuts; for (int k = loop ? -1 : 0; k <= (loop ? 1 : 0); ++k) for (double s : strokes) { const double i = s * sr + k * n0 + pad; if (i < 0.02 * sr || i > n - 0.02 * sr) continue; auto rms = [&] (int a, int b) { double e = 0; int m = 0; for (int c = 0; c < ch; ++c) for (int q = std::max (0, a); q < std::min (n, b); ++q, ++m) e += x[c][(size_t) q] * x[c][(size_t) q]; return m > 0 ? std::sqrt (e / m) : 0.0; }; const int T = (int) (sr / hz[(size_t) i]); const double was = rms ((int) i - T, (int) i - (int) (0.003 * sr)), now = rms ((int) i, (int) i + T); if (now > was * 2 && now > 1e-4) cuts.push_back (i); }
    std::sort (cuts.begin(), cuts.end()); std::vector<Part> parts; { double a = 0; for (size_t k = 0; k <= cuts.size(); ++k) { const double b = k < cuts.size() ? cuts[k] : n; if (b - a < 0.03 * sr && k < cuts.size()) continue; Part q; q.a = a; q.b = b; auto place = [&] (double i) { return turn[(size_t) juce::jlimit (0, n, (int) i)] * 2; }; q.first = a <= 0 ? 0 : std::min (F - 1, (int) std::ceil (place (a) + 1.8)); q.last = b >= n ? F - 1 : std::max (0, (int) std::floor (place (b) - 1.8)); if (q.last < q.first) q.first = q.last = juce::jlimit (0, F - 1, (int) ((place (a) + place (b)) / 2)); parts.push_back (q); a = b; } }
    // ---- a table per half period: the overtones as recorded, and as wanted
    const int R = P * 2; juce::dsp::FFT inv (order + 1); auto tables = [&] (const std::vector<Cx>& s, double shift, std::vector<float>& t) { t.assign ((size_t) (F * (R + 3)), 0.0f); for (int f = 0; f < F; ++f) { const int cap = std::min (H, (int) (sr * 0.47 / (fund[(size_t) f] * shift))); std::fill (spec.begin(), spec.end(), Cx()); for (int h = 1; h <= cap; ++h) { spec[(size_t) h] = s[(size_t) (f * S + h)] * 0.5f * (float) R; spec[(size_t) (R - h)] = std::conj (spec[(size_t) h]); } inv.perform (spec.data(), buf.data(), true); auto* q = &t[(size_t) (f * (R + 3))]; for (int i = 0; i < R; ++i) q[i + 1] = buf[(size_t) i].real(); q[0] = q[R]; q[R + 1] = q[1]; q[R + 2] = q[2]; } };
    auto sing = [&] (const std::vector<float>& t, double mult, double start, float gain, std::vector<float>& y)
    {
        auto at = [&] (const Part& q, double pos, double ph) { const double u = juce::jlimit ((double) q.first, (double) q.last, pos); const int k = (int) u; const float w = (float) (u - k); const double z = (ph - std::floor (ph)) * R; const int i = std::min (R - 1, (int) z); const float d = (float) (z - i); auto herm = [&] (const float* v) { const float c1 = 0.5f * (v[2] - v[0]), c2 = v[0] - 2.5f * v[1] + 2 * v[2] - 0.5f * v[3], c3 = 0.5f * (v[3] - v[0]) + 1.5f * (v[1] - v[2]); return ((c3 * d + c2) * d + c1) * d + v[1]; }; const float a = herm (&t[(size_t) (k * (R + 3) + i)]); return w < 1e-5f || k + 1 >= F ? a : a + (herm (&t[(size_t) ((k + 1) * (R + 3) + i)]) - a) * w; };
        const int fade = (int) (0.003 * sr); size_t k = 0; for (int i = 0; i < n; ++i) { while (k + 1 < parts.size() && i >= parts[k].b) ++k; const double pos = turn[(size_t) i] * 2, ph = turn[(size_t) i] * mult + start; float v = at (parts[k], pos, ph); if (k > 0 && i - parts[k].a < fade) { const float w = (float) (i - parts[k].a) / (float) fade; v = at (parts[k - 1], pos, ph) * (1 - w) + v * w; } y[(size_t) i] += v * gain; }
    };
    std::vector<float> rest[2], y[2]; double own = 0, whole = 0; std::vector<float> tab;
    for (int c = 0; c < ch; ++c) { if (stop()) return false; tables (C[c], 1, tab); y[c].assign ((size_t) n, 0.0f); sing (tab, 1, 0, 1, y[c]); rest[c].resize ((size_t) n); for (int i = 0; i < n; ++i) { const float r = x[c][(size_t) i] - y[c][(size_t) i]; rest[c][(size_t) i] = r; if (i >= pad && i < n - pad) { own += r * r; whole += x[c][(size_t) i] * x[c][(size_t) i]; } } }
    if (own > 0.2 * whole) return false;      // too much is left over: more than one voice
    // ---- the wanted overtones
    const float alpha = std::exp2 (p.body / 12), keep = 1 - std::min (1.0f, p.rebuild), take = std::min (1.0f, p.rebuild); std::vector<Cx> A[2], B[2]; std::vector<float> lev ((size_t) F, 0.0f); const bool twice = take > 0.001f && (p.octave != 0 || p.unison > 0.001f);
    for (int c = 0; c < ch; ++c)
    {
        if (stop()) return false; A[c] = C[c]; auto& a = A[c]; std::vector<double> sum ((size_t) S + 1); std::vector<float> env ((size_t) S);
        for (int f = 0; f < F; ++f)
        {
            auto* q = &a[(size_t) (f * S)]; const float f0 = fund[(size_t) f]; if (std::abs (p.body) > 0.01f) { sum[0] = 0; for (int h = 0; h < S; ++h) sum[(size_t) h + 1] = sum[(size_t) h] + std::norm (q[h]); for (int h = 1; h < S; ++h) { const int w = std::max (1, (int) ((120 + 0.1f * (float) h * f0) / f0)), lo = std::max (1, h - w), hi = std::min (S, h + w + 1); env[(size_t) h] = (float) std::sqrt ((sum[(size_t) hi] - sum[(size_t) lo]) / (hi - lo)) + 1e-8f; } }
            for (int h = 1; h < S; ++h) { float s = 1; if (std::abs (p.bright) > 0.001f) s *= std::pow (juce::jlimit (0.06f, 12.0f, ((float) h * f0 + 20) / 900.0f), p.bright * 0.75f); if (std::abs (p.body) > 0.01f) { const float pos = std::max (1.0f, (float) h / alpha); const int j = std::min (S - 2, (int) pos); const float e = pos < (float) S - 1 ? env[(size_t) j] + (env[(size_t) j + 1] - env[(size_t) j]) * (pos - (float) j) : 1e-8f; s *= juce::jlimit (0.03f, 20.0f, e / env[(size_t) h]); } q[h] *= s; }
        }
        if (p.smear > 0.001f) { const float k = std::exp (-1.0f / (1.0f + p.smear * p.smear * 30.0f)); for (int h = 1; h < S; ++h) { std::vector<float> m ((size_t) F); for (int f = 0; f < F; ++f) m[(size_t) f] = std::abs (a[(size_t) (f * S + h)]); auto v = m; for (int f = 1; f < F; ++f) v[(size_t) f] = v[(size_t) f] * (1 - k) + v[(size_t) f - 1] * k; for (int f = F - 2; f >= 0; --f) v[(size_t) f] = v[(size_t) f] * (1 - k) + v[(size_t) f + 1] * k; for (int f = 0; f < F; ++f) if (m[(size_t) f] > 1e-9f) a[(size_t) (f * S + h)] *= std::min (30.0f, v[(size_t) f] / m[(size_t) f]); } }
        B[c].assign (a.size(), Cx());
        for (int f = 0; f < F; ++f)
        {
            const auto* q = &a[(size_t) (f * S)]; auto* b = &B[c][(size_t) (f * S)]; const float f0 = fund[(size_t) f] * std::exp2 ((float) p.octave); const int cap = std::min (H, (int) (sr * 0.45 / f0)); double e = 0, we = 0, be = 0; for (int h = 1; h < S; ++h) { e += std::norm (q[h]); if (h <= cap) { const float w = waveLevel (p.wave, h, f0 * (float) h); we += w * w; } } const float level = (float) std::sqrt (e), ws = level / (float) std::sqrt (we + 1e-20); lev[(size_t) f] = std::max (lev[(size_t) f], level); if (level < 1e-8f) continue; const Cx lock = std::abs (q[1]) > 1e-9f ? q[1] / std::abs (q[1]) : Cx (0, -1);
            for (int h = 1; h <= cap; ++h)      // on a logarithmic scale between the waveform and the overtones of the recording, their phases included
            {
                const float m = std::abs (q[h]), w = waveLevel (p.wave, h, f0 * (float) h) * ws, fl = level * 1e-4f, t = p.character, v = t >= 0.999f ? m : t <= 0.001f ? w : std::max (0.0f, std::exp ((1 - t) * std::log (w + fl) + t * std::log (m + fl)) - fl); const Cx dir = q[h] * (t / (m + level * 0.01f)) + (h == 1 ? lock : Cx (0, -1)) * (1 - t) * 0.8f; const float d = std::abs (dir); b[h] = d > 1e-9f ? dir * (v / d) : Cx (0, -v); be += v * v;
            }
            const float fix = be > 0 ? (float) (level / std::sqrt (be)) : 0.0f; for (int h = 1; h <= cap; ++h) b[h] *= fix;
        }
        if (! twice) for (size_t i = 0; i < a.size(); ++i) a[i] = a[i] * keep + B[c][i] * take;
        else if (keep < 0.999f) for (auto& v : a) v *= std::cos (take * juce::MathConstants<float>::halfPi);
        tables (a, 1, tab); std::fill (y[c].begin(), y[c].end(), 0.0f); sing (tab, 1, 0, 1, y[c]);
        if (twice)
        {
            const double shift = std::exp2 ((double) p.octave); tables (B[c], shift * 1.02, tab); const float g2 = std::sin (take * juce::MathConstants<float>::halfPi); const int voices = p.unison > 0.001f ? 5 : 1;
            for (int v = 0; v < voices; ++v) { const double d = voices > 1 ? (v - 2) / 2.0 : 0; static const double start[5] { 0.13, 0.62, 0, 0.41, 0.87 }; const float amp = voices == 1 ? 1.0f : v == 2 ? 1 - 0.55f * p.unison : p.unison * 0.5f, side = (float) std::min (1.0, c == 0 ? 1 - d * 0.9 : 1 + d * 0.9); sing (tab, shift * std::exp2 (d * p.unison * 0.28 / 12), voices > 1 ? start[v] : 0, g2 * amp * side, y[c]); }
        }
    }
    if (ch == 1) { y[1] = y[0]; rest[1] = rest[0]; if (p.unison > 0.001f && twice) { std::fill (y[1].begin(), y[1].end(), 0.0f); std::vector<float> ta; tables (A[0], 1, ta); sing (ta, 1, 0, 1, y[1]); const double shift = std::exp2 ((double) p.octave); const float g2 = std::sin (take * juce::MathConstants<float>::halfPi); for (int v = 0; v < 5; ++v) { const double d = (v - 2) / 2.0; static const double start[5] { 0.13, 0.62, 0, 0.41, 0.87 }; sing (tab, shift * std::exp2 (d * p.unison * 0.28 / 12), start[v], g2 * (v == 2 ? 1 - 0.55f * p.unison : p.unison * 0.5f) * (float) std::min (1.0, 1 + d * 0.9), y[1]); } } }
    if (p.sub > 0.001f) { float l = 0; for (int i = 0; i < n; ++i) { const double t = juce::jlimit (0.0, F - 1.001, turn[(size_t) i] * 2); const int k = (int) t; const float want = lev[(size_t) k] + (lev[(size_t) k + 1] - lev[(size_t) k]) * (float) (t - k); l += (want - l) * 0.002f; const float v = l * p.sub * (float) std::sin (turn[(size_t) i] * tau * 0.5); y[0][(size_t) i] += v; y[1][(size_t) i] += v; } }
    // ---- what the pitch does not explain: picks, noise, the edges of the strokes
    const float gn = p.noise >= 0 ? 1 + 2 * p.noise : (1 + p.noise) * (1 + p.noise), gh = p.attack >= 0 ? 1 + 2.2f * p.attack : (1 + p.attack) * (1 + p.attack); std::vector<float> g3 ((size_t) n, gn); for (double c : cuts) for (int i = std::max (0, (int) (c - 0.012 * sr)); i < std::min (n, (int) (c + 0.06 * sr)); ++i) { const float w = i < c ? 0.5f - 0.5f * (float) std::cos (juce::MathConstants<double>::pi * (1 - (c - i) / (0.012 * sr))) : std::max (0.0f, 1 - (float) ((i - c) / (0.06 * sr))); g3[(size_t) i] = gn + (gh - gn) * w; }
    Buffer res (2, n0); const int xf = (int) (0.012 * sr); for (int c = 0; c < 2; ++c) { auto& r = rest[c]; auto all = [&] (int i) { return y[c][(size_t) i] + r[(size_t) i] * g3[(size_t) i]; }; for (int i = 0; i < n0; ++i) { float v = all (i + pad); if (loop && i < xf) { const float w = (float) i / (float) xf; v = v * w + all (i + pad + n0) * (1 - w); } res.setSample (c, i, v); } }      // the end runs into the beginning
    double a = 0, b = 0; for (int c = 0; c < 2; ++c) { const double u = in.getRMSLevel (std::min (c, ch - 1), 0, n0), v = res.getRMSLevel (c, 0, n0); a += u * u; b += v * v; } if (b > 0 && a > 0) res.applyGain ((float) juce::jlimit (0.1, 8.0, std::sqrt (a / b)));
    out = std::move (res); return ! stop();
}
} // namespace st
