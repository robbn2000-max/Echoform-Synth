#include "Stretch.h"
#include "rubberband/RubberBandStretcher.h"
#include <map>

namespace st
{
using RB = RubberBand::RubberBandStretcher;

static Buffer rubber (const Buffer& in, double sr, int outLen, double pitch, double formantScale, bool keepFormants, const std::map<size_t, size_t>& points, const std::atomic<bool>* cancel)
{
    const int ch = in.getNumChannels(), n = in.getNumSamples(); Buffer out (ch, outLen); out.clear();
    int opt = RB::OptionProcessOffline | RB::OptionEngineFiner | RB::OptionPitchHighQuality | RB::OptionChannelsTogether | RB::OptionThreadingNever | (keepFormants ? RB::OptionFormantPreserved : RB::OptionFormantShifted);
    RB rb ((size_t) sr, (size_t) ch, opt, outLen / (double) n, pitch); rb.setDebugLevel (0); if (formantScale > 0) rb.setFormantScale (formantScale);
    rb.setExpectedInputDuration ((size_t) n); constexpr int bs = 4096; rb.setMaxProcessSize (bs); if (points.size() > 1) rb.setKeyFrameMap (points);
    std::vector<const float*> ip ((size_t) ch); std::vector<float*> op ((size_t) ch);
    for (int i = 0; i < n; i += bs) { for (int c = 0; c < ch; ++c) ip[(size_t) c] = in.getReadPointer (c, i); const int m = std::min (bs, n - i); rb.study (ip.data(), (size_t) m, i + m >= n); }
    int got = 0; auto fetch = [&] { for (;;) { const int a = rb.available(); if (a <= 0 || got >= outLen) break; const int m = std::min (a, outLen - got); for (int c = 0; c < ch; ++c) op[(size_t) c] = out.getWritePointer (c, got); got += (int) rb.retrieve (op.data(), (size_t) m); } };
    for (int i = 0; i < n; i += bs) { if (cancel != nullptr && cancel->load()) return out; for (int c = 0; c < ch; ++c) ip[(size_t) c] = in.getReadPointer (c, i); const int m = std::min (bs, n - i); rb.process (ip.data(), (size_t) m, i + m >= n); fetch(); }
    fetch(); return out;
}

// a copy that carries on into itself on both sides
static Buffer wrapped (const Buffer& in, int pad)
{
    const int n = in.getNumSamples(); Buffer b (in.getNumChannels(), n + 2 * pad); for (int c = 0; c < in.getNumChannels(); ++c) { const auto* s = in.getReadPointer (c); auto* d = b.getWritePointer (c); for (int i = 0; i < n + 2 * pad; ++i) d[i] = s[((i - pad) % n + n) % n]; } return b;
}
static Buffer padded (const Buffer& in, int pad) { Buffer b (in.getNumChannels(), in.getNumSamples() + 2 * pad); b.clear(); for (int c = 0; c < in.getNumChannels(); ++c) b.copyFrom (c, pad, in, c, 0, in.getNumSamples()); return b; }
static Buffer middle (const Buffer& in, int start, int len) { Buffer b (in.getNumChannels(), len); b.clear(); const int m = std::min (len, in.getNumSamples() - start); if (m > 0) for (int c = 0; c < in.getNumChannels(); ++c) b.copyFrom (c, 0, in, c, start, m); return b; }

// The end of a stretched loop has other phases than its beginning. The last moment is led over into what sounds right before the
// beginning, which is the same music and runs into it without a seam.
static Buffer closed (const Buffer& all, int start, int len, int fade)
{
    Buffer b = middle (all, start, len); fade = std::min ({ fade, start, len / 4 }); if (fade < 8) return b; double ab = 0, aa = 1e-12, bb = 1e-12;
    for (int c = 0; c < b.getNumChannels(); ++c) { const auto *x = all.getReadPointer (c, start + len - fade), *y = all.getReadPointer (c, start - fade); for (int i = 0; i < fade; ++i) { ab += x[i] * y[i]; aa += x[i] * x[i]; bb += y[i] * y[i]; } }
    const float like = (float) juce::jlimit (0.0, 1.0, ab / std::sqrt (aa * bb));      // alike: gains add up to one, unlike: powers do
    for (int c = 0; c < b.getNumChannels(); ++c) { const auto *x = all.getReadPointer (c, start + len - fade), *y = all.getReadPointer (c, start - fade); auto* d = b.getWritePointer (c, len - fade); for (int i = 0; i < fade; ++i) { const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i + 1) / (float) fade), v = 1 - w, g = 1 / std::sqrt (v * v + w * w + 2 * v * w * like); d[i] = g * (v * x[i] + w * y[i]); } }
    return b;
}

Buffer stretch (const Buffer& in, double inRate, const StretchSpec& s, const std::atomic<bool>* cancel)
{
    const double sr = s.outRate; const int outLen = std::max (1, (int) std::lround (s.outSeconds * sr)); if (in.getNumSamples() < 8) { Buffer b (std::max (1, in.getNumChannels()), outLen); b.clear(); return b; }
    Buffer src = resample (in, inRate / sr); const int n = src.getNumSamples(); const double ratio = outLen / (double) n;
    const bool pitched = std::abs (s.semitones) > 0.001f, formed = std::abs (s.formant) > 0.01f; bool moved = false;
    std::vector<int> a, b;                                           // anchors in samples
    for (size_t i = 0; i < std::min (s.from.size(), s.to.size()); ++i)
    {
        const int x = (int) std::lround (s.from[i] * sr), y = (int) std::lround (s.to[i] * sr); if (x < 0 || x >= n - 64 || y < 0 || y >= outLen - 64) continue; if (! a.empty() && (x < a.back() + 64 || y < b.back() + 64)) continue;
        a.push_back (x); b.push_back (y); moved = moved || std::abs (y - x * ratio) > 2;
    }
    if (std::abs (outLen - n) <= 2 && ! pitched && ! formed && ! moved) return middle (src, 0, outLen);          // nothing to do: not one sample is touched

    const double pitch = std::pow (2.0, s.semitones / 12.0); const int pad = s.loop ? std::min (n, (int) (0.75 * sr)) : (int) (0.1 * sr), padOut = (int) std::lround (pad * ratio);
    const Buffer wide = s.loop ? wrapped (src, pad) : padded (src, pad); const int total = outLen + 2 * padOut; std::map<size_t, size_t> points;
    if (! a.empty() && moved)
    {
        // one pass through the loop, and the parts of it that repeat before and after
        auto put = [&] (int x, int y) { if (x <= 64 || y <= 64 || x >= wide.getNumSamples() - 64 || y >= total - 64) return; points[(size_t) x] = (size_t) y; };
        for (int k = s.loop ? -1 : 0; k <= (s.loop ? 1 : 0); ++k) for (size_t i = 0; i < a.size(); ++i) put (a[i] + pad + k * n, b[i] + padOut + k * outLen);
    }
    double fs = 0; if (formed) fs = std::pow (2.0, s.formant / 12.0) * (s.keepFormants ? 1.0 : pitch); const double rbFormant = formed ? (fs / pitch) : 0;
    const Buffer full = rubber (wide, sr, total, pitch, rbFormant, s.keepFormants, points, cancel); Buffer y = s.loop ? closed (full, padOut, outLen, (int) (0.04 * sr)) : middle (full, padOut, outLen);
    if (! s.strokes || a.empty() || (cancel != nullptr && cancel->load())) return y;

    // ---- drums: put the recorded strokes back on top. Between the end of a stroke and the next one the stretched version fills the gap.
    Buffer hit = pitched && s.varispeed ? resample (src, pitch) : Buffer(); if (pitched && ! s.varispeed)
    {
        // pitch without touching the length: taken from a version at the original tempo, which has far less to correct
        const Buffer w = s.loop ? wrapped (src, pad) : padded (src, pad); hit = middle (rubber (w, sr, w.getNumSamples(), pitch, rbFormant, s.keepFormants, {}, cancel), pad, n);
    }
    if (! pitched) hit = src; const double speed = pitched && s.varispeed ? pitch : 1.0; const int hn = hit.getNumSamples(), count = (int) a.size();
    const int in0 = (int) (0.0015 * sr), chans = y.getNumChannels(), mir = (int) (0.06 * sr); Buffer out (chans, outLen), fill (chans, outLen); out.clear(); fill.clear(); std::vector<float> env ((size_t) outLen, 0.0f); bool filled = false;
    auto into = [&] (int i2) { if (s.loop) return (i2 % outLen + outLen) % outLen; return i2 < 0 || i2 >= outLen ? -1 : i2; }; auto from = [&] (int i2) { if (s.loop) return (i2 % hn + hn) % hn; return i2 < 0 || i2 >= hn ? -1 : i2; };
    for (int i = 0; i < count; ++i)
    {
        if (cancel != nullptr && cancel->load()) return out;
        const int sx = (int) (a[(size_t) i] / speed), at = b[(size_t) i], nextA = i + 1 < count ? a[(size_t) i + 1] : s.loop ? a[0] + n : n, nextB = i + 1 < count ? b[(size_t) i + 1] : (s.loop ? b[0] + outLen : outLen), dist = nextB - at, have = std::max (64, (int) ((nextA - a[(size_t) i]) / speed));
        const bool gap = have < dist; const int use = gap ? have - in0 : dist, fade = gap ? std::min (use / 3, (int) (0.045 * sr)) : std::min (in0, use);
        if (gap)
        {
            // The rest up to the next stroke is made from this stroke alone. The next one is not in the material, so nothing of it can be heard too early.
            const int w = nextA - a[(size_t) i] - in0; if (w > 256)
            {
                Buffer seg (chans, w + 2 * mir); auto orig = [&] (int k) { k = k < 0 ? -k : k >= w ? 2 * w - 2 - k : k; k = juce::jlimit (0, w - 1, k) + a[(size_t) i]; if (s.loop) k %= n; return k < n ? k : n - 1; };      // mirrored at both ends
                for (int c = 0; c < chans; ++c) { auto* d = seg.getWritePointer (c); const auto* x = src.getReadPointer (c); for (int k = 0; k < w + 2 * mir; ++k) d[k] = x[orig (k - mir)]; }
                const double r = dist / (double) w; const int pre = (int) std::lround (mir * r), all = dist + 2 * pre; const auto z = rubber (seg, sr, all, pitch, rbFormant, s.keepFormants, {}, cancel); const int start = std::max (0, use - fade);
                for (int c = 0; c < chans; ++c) { const auto* q = z.getReadPointer (c); auto* d = fill.getWritePointer (c); for (int k = start; k < dist; ++k) if (const int p = into (at + k); p >= 0 && pre + k < all) d[p] = q[pre + k]; } filled = true;
            }
        }
        for (int k = -in0; k < use; ++k)
        {
            const int p = into (at + k), q = from (sx + k); if (p < 0 || q < 0) continue;
            float w = k < 0 ? 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (k + in0) / (float) in0) : 1.0f; if (k >= use - fade) w = std::min (w, 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (k - use + fade) / (float) fade));
            env[(size_t) p] += w; for (int c = 0; c < chans; ++c) out.addSample (c, p, w * hit.getSample (c, q));
        }
    }
    // before the first stroke of a recording that is no loop, and where a stroke was too short: the stretched version as it is
    const int first = s.loop ? 0 : std::max (0, b[0] - in0);
    for (int c = 0; c < chans; ++c) { auto* o = out.getWritePointer (c); const auto *f = fill.getReadPointer (c), *g = y.getReadPointer (c); for (int i = 0; i < outLen; ++i) { const float e = std::min (1.0f, env[(size_t) i]); if (e < 1) o[i] += (1 - e) * (i < first || ! filled ? g[i] : f[i]); } }
    return out;
}

std::vector<double> groove (const std::vector<double>& t, double bpm, double len, float strength, float swing, int grid)
{
    std::vector<double> r; const double g = 60.0 / bpm / grid;
    for (auto x : t) { const long k = std::lround (x / g); double want = k * g; if ((k & 1) != 0) want += swing * g * 0.5; double y = x + (want - x) * strength; if ((k & 1) != 0 && strength < 1) y += swing * g * 0.5 * (1 - strength); if (! r.empty()) y = std::max (y, r.back() + 0.004); r.push_back (juce::jlimit (0.0, std::max (0.0, len - 0.004), y)); }
    return r;
}
} // namespace st
