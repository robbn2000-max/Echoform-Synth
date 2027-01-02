#include "Transcriber.h"
#include "Analysis.h"
#include "SongstarterData.h"

namespace st
{
namespace
{
constexpr int F = Transcriber::framesPerWindow, B = 264, CQ = 309;

struct Net
{
    const float *cqRe, *cqIm, *low, *len, *norm, *w1, *b1, *w2, *b2, *w3, *b3, *w4, *b4, *w5, *b5, *w6, *b6;
    Net()
    {
        const auto* p = reinterpret_cast<const float*> (SongstarterData::basicpitch_bin);
        auto take = [&p] (int n) { const auto* q = p; p += n; return q; };
        cqRe = take (36 * 256); cqIm = take (36 * 256); low = take (256); len = take (CQ); norm = take (2);
        w1 = take (8 * 8 * 3 * 39); b1 = take (8); w2 = take (8 * 25); b2 = take (1); w3 = take (32 * 49); b3 = take (32);
        w4 = take (32 * 21); b4 = take (1); w5 = take (32 * 8 * 25); b5 = take (32); w6 = take (33 * 9); b6 = take (1);
        jassert ((const char*) p - SongstarterData::basicpitch_bin == SongstarterData::basicpitch_binSize);
    }
};

// 2-D convolution over (time, pitch), "same" size in time, stride in pitch. x: [ci][F][wi], y: [co][F][wo]
void conv (const std::vector<float>& x, int ci, int wi, std::vector<float>& y, int co, int wo, const float* w, const float* bias, int kt, int kf, int stride, int padF)
{
    y.assign ((size_t) (co * F * wo), 0.0f);
    for (int o = 0; o < co; ++o)
    {
        auto* yo = &y[(size_t) (o * F * wo)]; std::fill (yo, yo + F * wo, bias[o]);
        for (int i = 0; i < ci; ++i) for (int a = 0; a < kt; ++a) for (int b = 0; b < kf; ++b)
        {
            const float k = w[((o * ci + i) * kt + a) * kf + b]; const int off = b - padF;
            int j0 = 0; while (j0 * stride + off < 0) ++j0; int j1 = wo; while (j1 > j0 && (j1 - 1) * stride + off >= wi) --j1;
            for (int t = std::max (0, kt / 2 - a), te = std::min (F, F + kt / 2 - a); t < te; ++t)
            {
                const auto* in = x.data() + ((i * F + t + a - kt / 2) * wi + off); auto* out = yo + t * wo;
                if (stride == 1) for (int j = j0; j < j1; ++j) out[j] += k * in[j];
                else for (int j = j0; j < j1; ++j) out[j] += k * in[j * stride];
            }
        }
    }
}
void relu (std::vector<float>& v) { for (auto& x : v) x = std::max (0.0f, x); }
void sigmoid (std::vector<float>& v) { for (auto& x : v) x = 1.0f / (1.0f + std::exp (-x)); }
}

void Transcriber::runWindow (const float* audio, float* noteOut, float* onsetOut, float* contourOut)
{
    static const Net net;
    // constant-Q spectrum: the same 36 kernels on nine versions of the signal, each half the rate of the one before
    std::vector<float> x (audio, audio + window), q ((size_t) (F * 36 * 9), 0.0f);
    for (int oct = 0; oct < 9; ++oct)
    {
        const int n = (int) x.size(), h = hop >> oct; std::vector<float> p ((size_t) (n + 256));
        for (int i = 0; i < n + 256; ++i) { int j = i - 128; if (j < 0) j = -j; if (j >= n) j = 2 * n - 2 - j; p[(size_t) i] = x[(size_t) j]; }
        for (int t = 0; t < F && t * h + 256 <= n + 256; ++t) for (int k = 0; k < 36; ++k)
        {
            float re = 0, im = 0; const auto *a = net.cqRe + k * 256, *b = net.cqIm + k * 256, *s = &p[(size_t) (t * h)];
            for (int i = 0; i < 256; ++i) { re += a[i] * s[i]; im += b[i] * s[i]; }
            q[(size_t) (t * 324 + (8 - oct) * 36 + k)] = re * re + im * im;
        }
        if (oct == 8) break;
        std::vector<float> d ((size_t) ((n + 254 - 256) / 2 + 1)), z ((size_t) (n + 254), 0.0f); std::copy (x.begin(), x.end(), z.begin() + 127);
        for (size_t i = 0; i < d.size(); ++i) { float s = 0; const auto* a = &z[i * 2]; for (int k = 0; k < 256; ++k) s += net.low[k] * a[k]; d[i] = s; }
        x = std::move (d);
    }
    // loudness in dB, scaled to 0..1 over the window
    std::vector<float> c ((size_t) (F * CQ)); float lo = 1e9f, hi = -1e9f;
    for (int t = 0; t < F; ++t) for (int k = 0; k < CQ; ++k)
    {
        const float v = 4.342944622f * std::log (q[(size_t) (t * 324 + 324 - CQ + k)] * net.len[k] * net.len[k] + 1.0e-10f);
        c[(size_t) (t * CQ + k)] = v; lo = std::min (lo, v); hi = std::max (hi, v);
    }
    const float span = hi - lo; for (auto& v : c) v = (span > 0 ? (v - lo) / span : 0.0f) * net.norm[0] + net.norm[1];
    // harmonic stacking: the overtones of a pitch become channels at the same place
    static constexpr int shift[8] { -36, 0, 36, 57, 72, 84, 93, 101 };
    std::vector<float> h ((size_t) (8 * F * B), 0.0f), a, contour, b, note, d, onset;
    for (int i = 0; i < 8; ++i) for (int t = 0; t < F; ++t) for (int k = 0; k < B; ++k) { const int s = k + shift[i]; if (s >= 0 && s < CQ) h[(size_t) ((i * F + t) * B + k)] = c[(size_t) (t * CQ + s)]; }
    conv (h, 8, B, a, 8, B, net.w1, net.b1, 3, 39, 1, 19); relu (a);
    conv (a, 8, B, contour, 1, B, net.w2, net.b2, 5, 5, 1, 2); sigmoid (contour);
    conv (contour, 1, B, b, 32, 88, net.w3, net.b3, 7, 7, 3, 2); relu (b);
    conv (b, 32, 88, note, 1, 88, net.w4, net.b4, 7, 3, 1, 1); sigmoid (note);
    conv (h, 8, B, d, 32, 88, net.w5, net.b5, 5, 5, 3, 1); relu (d);
    std::vector<float> both (note); both.insert (both.end(), d.begin(), d.end());
    conv (both, 33, 88, onset, 1, 88, net.w6, net.b6, 3, 3, 1, 1); sigmoid (onset);
    std::copy (note.begin(), note.end(), noteOut); std::copy (onset.begin(), onset.end(), onsetOut); std::copy (contour.begin(), contour.end(), contourOut);
}

Transcriber::Activations Transcriber::analyse (const std::vector<float>& mono, double sr, const std::function<bool (float)>& progress)
{
    const auto x = resampleMono (mono, sr / rate); constexpr int pad = 15, step = window - 2 * pad * hop, keep = F - 2 * pad;
    std::vector<float> padded ((size_t) (pad * hop), 0.0f); padded.insert (padded.end(), x.begin(), x.end());
    const int wins = (int) std::ceil (padded.size() / (double) step);
    Activations r; std::vector<float> w ((size_t) window), n ((size_t) (F * 88)), o (n.size()), c ((size_t) (F * B));
    for (int i = 0; i < wins; ++i)
    {
        std::fill (w.begin(), w.end(), 0.0f); const size_t from = (size_t) (i * step); std::copy (padded.begin() + (long) from, padded.begin() + (long) std::min (padded.size(), from + window), w.begin());
        runWindow (w.data(), n.data(), o.data(), c.data());
        for (int f = 0; f < keep; ++f)
        {
            const double t = (i * (double) step + f * (double) hop) / rate;
            if (i + 1 < wins && f * hop >= step) break;                                // the next window goes on from here
            if (t > (double) x.size() / rate) break;
            r.time.push_back (t); ++r.frames; const int k = f + pad;
            r.note.insert (r.note.end(), n.begin() + k * 88, n.begin() + (k + 1) * 88); r.onset.insert (r.onset.end(), o.begin() + k * 88, o.begin() + (k + 1) * 88);
            r.contour.insert (r.contour.end(), c.begin() + k * B, c.begin() + (k + 1) * B);
        }
        if (progress && ! progress ((float) (i + 1) / (float) wins)) return {};
    }
    return r;
}

std::vector<Note> Transcriber::notes (const Activations& a, const Options& opt)
{
    const int n = a.frames; std::vector<Note> out; if (n < 4) return out;
    auto frames = a.note, onsets = a.onset; auto at = [] (int t, int p) { return (size_t) (t * 88 + p); };
    for (int t = 0; t < n; ++t) for (int p = 0; p < 88; ++p) if (p + 21 < opt.lowest || p + 21 > opt.highest) frames[at (t, p)] = onsets[at (t, p)] = 0;
    // a sudden rise of a note counts as an onset as well
    {
        std::vector<float> d (frames.size(), 0.0f); float mo = 0, md = 1e-9f;
        for (int t = 2; t < n; ++t) for (int p = 0; p < 88; ++p) { const float v = std::max (0.0f, std::min (frames[at (t, p)] - frames[at (t - 1, p)], frames[at (t, p)] - frames[at (t - 2, p)])); d[at (t, p)] = v; md = std::max (md, v); }
        for (auto v : onsets) mo = std::max (mo, v); for (size_t i = 0; i < d.size(); ++i) onsets[i] = std::max (onsets[i], mo * d[i] / md);
    }
    const int tol = 11, minLen = std::max (2, (int) std::lround (opt.minSeconds * rate / hop)); auto left = frames;
    auto clear = [&] (int t, int p) { left[at (t, p)] = 0; if (p < 87) left[at (t, p + 1)] = 0; if (p > 0) left[at (t, p - 1)] = 0; };
    auto add = [&] (int s, int e, int p) { float m = 0; for (int t = s; t < e; ++t) m += a.note[at (t, p)]; out.push_back ({ a.time[(size_t) s], a.time[(size_t) std::min (e, n - 1)], p + 21, m / (float) std::max (1, e - s) }); };
    for (int s = n - 2; s >= 0; --s) for (int p = 87; p >= 0; --p)
    {
        const float v = onsets[at (s, p)]; if (v < opt.onset) continue; if (s > 0 && onsets[at (s - 1, p)] >= v) continue; if (onsets[at (s + 1, p)] >= v) continue;
        int i = s + 1, k = 0; while (i < n - 1 && k < tol) { k = left[at (i, p)] < opt.frame ? k + 1 : 0; ++i; } i -= k;
        if (i - s <= minLen) continue; for (int t = s; t < i; ++t) clear (t, p); add (s, i, p);
    }
    for (;;)                                                                          // notes without a clear beginning
    {
        const auto m = std::max_element (left.begin(), left.end()); if (*m <= opt.frame) break; const int pos = (int) (m - left.begin()), mid = pos / 88, p = pos % 88; left[(size_t) pos] = 0;
        int i = mid + 1, k = 0; while (i < n - 1 && k < tol) { k = left[at (i, p)] < opt.frame ? k + 1 : 0; clear (i, p); ++i; } const int e = i - 1 - k;
        i = mid - 1; k = 0; while (i > 0 && k < tol) { k = left[at (i, p)] < opt.frame ? k + 1 : 0; clear (i, p); --i; } const int s = i + 1 + k;
        if (e - s > minLen) add (s, e, p);
    }
    std::sort (out.begin(), out.end(), [] (const Note& x, const Note& y) { return x.start != y.start ? x.start < y.start : x.pitch < y.pitch; });
    {
        // overtones of a strong note that starts at the same time are part of its sound, not notes of their own
        static constexpr int over[] { 12, 19, 24, 28, 31, 34, 36, 38, 40, 43, 48 }; std::vector<Note> v;
        for (auto& q : out)
        {
            bool ghost = false; for (auto& l : out) if (! ghost && l.pitch < q.pitch && std::find (std::begin (over), std::end (over), q.pitch - l.pitch) != std::end (over) && l.start < q.start + 0.05 && l.end > q.start + 0.02)
            { const bool far = q.pitch - l.pitch > 12; ghost = q.velocity < l.velocity * (far ? 0.85f : 0.7f) && (q.end - q.start) < (l.end - l.start) * (far ? 0.85 : 0.6); }
            if (! ghost) v.push_back (q);
        }
        out = std::move (v);
    }
    if (opt.mono)
    {
        // one voice: where notes overlap the stronger one wins; a weak octave on top of it is an overtone
        std::vector<Note> v; for (auto& q : out)
        {
            if (! v.empty() && q.start < v.back().end - 0.03)
            {
                auto& l = v.back();
                if (q.start - l.start < 0.05) { if (q.velocity * (q.end - q.start) > l.velocity * (l.end - l.start) * (q.pitch > l.pitch ? 1.6 : 0.7)) l = q; continue; }
                const bool inside = std::min (l.end, q.end) - q.start > 0.5 * (q.end - q.start);      // one that goes on alone afterwards is a note of its own
                if (inside && (q.velocity < l.velocity * 0.75f || (q.pitch - l.pitch) % 12 == 0)) continue;
                l.end = q.start;
            }
            v.push_back (q);
        }
        out = std::move (v);
    }
    return out;
}

std::vector<Note> Transcriber::transcribe (const Buffer& b, double sr, const Options& o, const std::function<bool (float)>& progress)
{
    auto x = toMono (b); const int n = (int) x.size(); if (n < 2048) return {}; const double len = n / sr;
    // a loop is heard with what comes before and after it, otherwise notes across the seam get lost
    const int pad = o.loop ? std::min (n, (int) sr) : 0; std::vector<float> y; if (pad > 0) { y.assign (x.end() - pad, x.end()); y.insert (y.end(), x.begin(), x.end()); y.insert (y.end(), x.begin(), x.begin() + pad); }
    const auto& in = pad > 0 ? y : x; const double off = pad / sr; auto found = notes (analyse (in, sr, progress), o); const auto hits = findHits (in, sr, 0.35f);
    auto hitNear = [&] (double t, double w) -> const Hit* { const Hit* h = nullptr; for (auto& q : hits) if (std::abs (q.time - t) < w && (h == nullptr || std::abs (q.time - t) < std::abs (h->time - t))) h = &q; return h; };
    // the network sees time in steps of 12 ms and is late on soft attacks: the strokes in the recording give the exact place
    std::sort (found.begin(), found.end(), [] (const Note& p, const Note& q) { return p.start < q.start; }); std::vector<Note> r;
    for (auto& q : found) if (auto* h = hitNear (q.start, 0.065)) q.start = std::min (h->time, q.end - 0.03);
    for (auto& q : found)
    {
        // a note that breaks off and goes on without a new stroke is one note
        Note* before = nullptr; for (auto& p : r) if (p.pitch == q.pitch && std::abs (q.start - p.end) < 0.07) before = &p;
        if (before != nullptr && hitNear (q.start, 0.03) == nullptr) { before->end = q.end; before->velocity = std::max (before->velocity, q.velocity); continue; }
        r.push_back (q);
    }
    if (o.mono)
    {
        // the same note played again without a gap: split where the recording has a new stroke
        for (auto& h : hits) for (size_t i = 0; i < r.size(); ++i) if (h.strength > 0.25f && h.time > r[i].start + 0.09 && h.time < r[i].end - 0.07)
        { bool other = false; for (auto& q : r) other = other || std::abs (q.start - h.time) < 0.07; if (! other) { auto c = r[i]; c.start = h.time; r[i].end = h.time; r.push_back (c); } break; }
        std::sort (r.begin(), r.end(), [] (const Note& p, const Note& q) { return p.start < q.start; }); for (size_t i = 0; i + 1 < r.size(); ++i) r[i].end = std::min (r[i].end, r[i + 1].start);
    }
    // The wobble of a held tone (two close voices beating, a tremolo) looks like new strokes. A real one makes this very note louder, at
    // once: the same pitch again without that is still the same note.
    {
        auto loud = [&] (int pitch, double t) { double top2 = 0; for (int h = 1; h <= 3; ++h) { const double f = 440 * std::exp2 ((pitch - 69) / 12.0) * h, w = 6.283185307179586 * f / sr; const int len2 = (int) (sr * juce::jlimit (0.03, 0.06, 3 / f)), a = (int) (t * sr) - len2 / 2; if (a < 0 || a + len2 > (int) in.size()) continue; double re = 0, im = 0; for (int i = 0; i < len2; ++i) { const double g = 0.5 - 0.5 * std::cos (6.283185307179586 * i / len2), s = g * in[(size_t) (a + i)]; re += s * std::cos (w * i); im += s * std::sin (w * i); } top2 += (re * re + im * im) / ((double) len2 * len2); } return 10 * std::log10 (top2 + 1e-12); };
        std::vector<Note> held; for (auto& q : r)
        {
            Note* l = nullptr; for (auto& p : held) if (p.pitch == q.pitch && q.start - p.end < 0.08 && q.start > p.start) l = &p;
            if (l != nullptr) { double low = 1e9, high = -1e9; for (double t = -0.07; t < -0.015; t += 0.01) low = std::min (low, loud (q.pitch, q.start + t)); for (double t = 0.02; t < 0.1; t += 0.01) high = std::max (high, loud (q.pitch, q.start + t)); bool same = high - low < 4.5;
                if (! same && o.mono && high - low < 9) { double before = -1e9; for (double t = 0.07; t < 0.4 && q.start - t > l->start + 0.02; t += 0.01) before = std::max (before, loud (q.pitch, q.start - t)); same = high < before + 1.0; }      // it only comes back to where it was
                if (same) { l->end = std::max (l->end, q.end); l->velocity = std::max (l->velocity, q.velocity); continue; } }
            held.push_back (q);
        }
        r = std::move (held);
    }
    // the network says how sure it is, not how loud the note was: take the level from the recording
    std::vector<Note> out; std::vector<float> lv; float top = 1e-6f;
    for (auto& q : r)
    {
        float e = 0; const int s = std::max (0, (int) (q.start * sr)), l = std::min ((int) (0.09 * sr), (int) in.size() - s); for (int i = 0; i < l; ++i) e += in[(size_t) (s + i)] * in[(size_t) (s + i)]; const float v = std::sqrt (e / (float) std::max (1, l)) * (0.5f + q.velocity);
        q.start -= off; q.end -= off; if (q.start < -0.03 || q.start > len - 0.03) continue; q.start = std::max (0.0, q.start); q.end = std::min (q.end, o.loop ? q.start + len : len); if (q.end - q.start < 0.02) continue; out.push_back (q); lv.push_back (v); top = std::max (top, v);
    }
    for (size_t i = 0; i < out.size(); ++i) out[i].velocity = juce::jlimit (0.12f, 1.0f, 0.95f * std::pow (lv[i] / top, 0.55f));
    std::sort (out.begin(), out.end(), [] (const Note& p, const Note& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; }); return out;
}
} // namespace st
