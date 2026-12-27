#include "Wavetable.h"
#include "SoundMatcher.h"
#include <juce_dsp/juce_dsp.h>
#include <mutex>

namespace ef
{
static std::vector<float> resampleCycle (const std::vector<float>& c)
{
    std::vector<float> out (Wavetable::size);
    const int n = (int) c.size();
    if (n == Wavetable::size) return c;
    for (int i = 0; i < Wavetable::size; ++i)
    {
        const double p = (double) i * n / Wavetable::size;
        const int a = (int) p; const float f = (float) (p - a);
        out[(size_t) i] = c[(size_t) (a % n)] * (1 - f) + c[(size_t) ((a + 1) % n)] * f;
    }
    return out;
}

Wavetable::Ptr Wavetable::fromCycles (const std::vector<std::vector<float>>& cycles, const juce::String& nm, bool normalise)
{
    Ptr t = new Wavetable();
    t->name = nm;
    t->frames = std::max (1, (int) cycles.size());
    t->data.assign ((size_t) (t->frames * levels * stride), 0.0f);
    juce::dsp::FFT fft (11);
    std::vector<float> buf (size * 2), spec (size * 2);
    float peak = 1e-9f;
    for (int f = 0; f < t->frames; ++f)
    {
        auto cyc = cycles.empty() ? std::vector<float> (size, 0.0f) : resampleCycle (cycles[(size_t) f]);
        // remove DC
        double dc = 0; for (auto v : cyc) dc += v; dc /= size; for (auto& v : cyc) v -= (float) dc;
        t->raw.push_back (cyc);
        std::fill (spec.begin(), spec.end(), 0.0f);
        std::copy (cyc.begin(), cyc.end(), spec.begin());
        fft.performRealOnlyForwardTransform (spec.data(), false);  // full interleaved complex spectrum
        for (int l = 0; l < levels; ++l)
        {
            const int maxH = 1024 >> l;
            buf = spec;
            for (int k = maxH + 1; k < size - maxH; ++k) { buf[(size_t) (2 * k)] = 0; buf[(size_t) (2 * k + 1)] = 0; }
            fft.performRealOnlyInverseTransform (buf.data());
            float* dst = &t->data[(size_t) ((f * levels + l) * stride)];
            for (int i = 0; i < size; ++i) { dst[i] = buf[(size_t) i]; peak = std::max (peak, std::abs (dst[i])); }
            dst[size] = dst[0];
        }
    }
    if (normalise)
    {
        const float g = 1.0f / peak;
        for (auto& v : t->data) v *= g;
    }
    return t;
}

Wavetable::Ptr Wavetable::fromAudio (const float* x, int len, double sr, const juce::String& nm)
{
    std::vector<std::vector<float>> cycles;
    if (len >= size && len % size == 0 && len / size <= 256)
    {
        // classic wavetable file: consecutive 2048-sample frames
        const int n = len / size;
        const int step = std::max (1, n / 64);
        for (int f = 0; f < n; f += step) cycles.emplace_back (x + f * size, x + (f + 1) * size);
    }
    else if (len <= 4096)
        cycles.emplace_back (x, x + len);                 // a single cycle
    else
    {
        // any sound: slice 16 single cycles at the detected pitch period
        float conf = 0;
        const int probe = std::min (len / 4, (int) (sr * 0.1));
        float f0 = detectPitch (x + probe, std::min (len - probe, 4096), sr, conf);
        int period = (f0 > 20 && conf > 0.5f) ? (int) std::round (sr / f0) : 1024;
        period = juce::jlimit (32, std::max (32, len / 17), period);
        for (int k = 0; k < 16; ++k)
        {
            const int start = (int) ((double) (len - period - 1) * k / 15.0);
            // align on a rising zero crossing near the start
            int s = start;
            for (int j = 0; j < period && s + 1 + period < len; ++j, ++s) if (x[s] <= 0 && x[s + 1] > 0) break;
            if (s + period >= len) s = std::max (0, len - period - 1);
            cycles.emplace_back (x + s, x + s + period);
        }
    }
    return fromCycles (cycles, nm);
}

// ------------------------------------------------------------------ built-in tables
static std::vector<float> additive (const std::function<float (int)>& amp, const std::function<float (int)>& phase = nullptr)
{
    std::vector<float> c (Wavetable::size, 0.0f);
    for (int h = 1; h <= 256; ++h)
    {
        const float a = amp (h);
        if (std::abs (a) < 1e-6f) continue;
        const float ph = phase ? phase (h) : 0.0f;
        for (int i = 0; i < Wavetable::size; ++i)
            c[(size_t) i] += a * std::sin (6.2831853f * (float) h * i / Wavetable::size + ph);
    }
    return c;
}

static std::vector<Wavetable::Ptr> makeBuiltins()
{
    std::vector<Wavetable::Ptr> t;
    const int F = 16;
    auto frames = [F] (const std::function<std::vector<float> (float)>& gen)
    {
        std::vector<std::vector<float>> c;
        for (int f = 0; f < F; ++f) c.push_back (gen ((float) f / (F - 1)));
        return c;
    };
    const int N = Wavetable::size;
    // 1 Klassik: sine -> triangle -> saw -> square
    t.push_back (Wavetable::fromCycles (frames ([] (float p)
    {
        auto tri = [] (int h) { return h % 2 ? (((h - 1) / 2) % 2 ? -1.0f : 1.0f) * 8.0f / (9.8696f * h * h) : 0.0f; };
        auto saw = [] (int h) { return 2.0f / (3.14159f * h) * (h % 2 ? 1.0f : -1.0f); };
        auto sq  = [] (int h) { return h % 2 ? 4.0f / (3.14159f * h) : 0.0f; };
        const float s = p * 3.0f; const int seg = std::min (2, (int) s); const float fr = s - seg;
        return additive ([&] (int h)
        {
            const float sine = h == 1 ? 1.0f : 0.0f;
            const float a0 = seg == 0 ? sine : (seg == 1 ? tri (h) : saw (h));
            const float a1 = seg == 0 ? tri (h) : (seg == 1 ? saw (h) : sq (h));
            return a0 * (1 - fr) + a1 * fr;
        });
    }), "Klassik"));
    // 2 Obertoene
    t.push_back (Wavetable::fromCycles (frames ([] (float p)
    {
        const float maxH = 1.0f + p * p * 63.0f;
        return additive ([maxH] (int h) { return h <= maxH ? 1.0f / std::sqrt ((float) h) * std::min (1.0f, maxH - h + 1) : 0.0f; });
    }), juce::String::fromUTF8 ("Obertöne")));
    // 3 Formant (vowels a e i o u)
    t.push_back (Wavetable::fromCycles (frames ([] (float p)
    {
        static const float fm[5][2] = { { 800, 1200 }, { 500, 1900 }, { 300, 2300 }, { 500, 900 }, { 320, 800 } };
        const float s = p * 4.0f; const int a = std::min (3, (int) s); const float fr = s - a;
        const float f1 = fm[a][0] * (1 - fr) + fm[a + 1][0] * fr, f2 = fm[a][1] * (1 - fr) + fm[a + 1][1] * fr;
        const float base = 110.0f;
        return additive ([=] (int h)
        {
            const float f = base * h;
            const float g = std::exp (-std::pow ((f - f1) / 120.0f, 2.0f)) + 0.6f * std::exp (-std::pow ((f - f2) / 180.0f, 2.0f));
            return (g + 0.02f) / std::sqrt ((float) h);
        });
    }), "Formant (Vokale)"));
    // 4 PWM
    t.push_back (Wavetable::fromCycles (frames ([N] (float p)
    {
        const float w = 0.5f - 0.45f * p;
        std::vector<float> c ((size_t) N);
        for (int i = 0; i < N; ++i) c[(size_t) i] = (float) i / N < w ? 1.0f : -1.0f;
        return c;
    }), "Pulsbreite"));
    // 5 Sync sweep
    t.push_back (Wavetable::fromCycles (frames ([N] (float p)
    {
        const float ratio = 1.0f + p * 7.0f;
        std::vector<float> c ((size_t) N);
        for (int i = 0; i < N; ++i) { float ph = std::fmod ((float) i / N * ratio, 1.0f); c[(size_t) i] = 2.0f * ph - 1.0f; }
        return c;
    }), "Sync-Sweep"));
    // 6 FM bell
    t.push_back (Wavetable::fromCycles (frames ([N] (float p)
    {
        const float idx = p * 6.0f;
        std::vector<float> c ((size_t) N);
        for (int i = 0; i < N; ++i) { const float x = 6.2831853f * i / N; c[(size_t) i] = std::sin (x + idx * std::sin (3.0f * x)); }
        return c;
    }), "FM-Glocke"));
    // 7 Digital steps
    t.push_back (Wavetable::fromCycles (frames ([N] (float p)
    {
        const int steps = (int) (32 - p * 29);
        std::vector<float> c ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const float ph = std::floor ((float) i / N * steps) / steps;
            c[(size_t) i] = std::sin (6.2831853f * ph) * 0.7f + (ph < 0.5f ? 0.3f : -0.3f);
        }
        return c;
    }), "Digital"));
    // 8 Spectral motion
    t.push_back (Wavetable::fromCycles (frames ([] (float p)
    {
        return additive ([p] (int h)
        {
            juce::Random r (h * 7919);
            const float a = r.nextFloat(), b = r.nextFloat(), c = r.nextFloat();
            const float wob = 0.5f + 0.5f * std::sin (6.2831853f * (p * (0.5f + 2.0f * b) + c));
            return h > 48 ? 0.0f : a * wob / std::pow ((float) h, 0.7f);
        }, [] (int h) { return (float) h * 1.7f; });
    }), "Spektral-Wandel"));
    return t;
}

static std::vector<Wavetable::Ptr>& builtins()
{
    static std::vector<Wavetable::Ptr> t = makeBuiltins();   // C++11 guarantees thread-safe init
    return t;
}

const Wavetable* analogMorphTable()
{
    static Wavetable::Ptr t = []
    {
        constexpr int frames = 129;
        std::vector<std::vector<float>> cycles;
        for (int f = 0; f < frames; ++f)
        {
            const float w = (float) f / (float) (frames - 1) * 4.0f;
            const int seg = std::min (3, (int) w);
            const float fr = w - (float) seg;
            std::vector<float> c (Wavetable::size);
            for (int i = 0; i < Wavetable::size; ++i)
            {
                const float ph = (float) i / (float) Wavetable::size;
                const float sine = std::sin (6.2831853f * ph);
                const float tri = ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f);
                float t2 = ph + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                const float saw = 2.0f * t2 - 1.0f;
                auto pulse = [ph] (float pw) { return (ph < pw ? 1.0f : -1.0f) - (2.0f * pw - 1.0f); };
                float v;
                switch (seg)
                {
                    case 0:  v = sine * (1.0f - fr) + tri * fr; break;
                    case 1:  v = tri * (1.0f - fr) + saw * fr; break;
                    case 2:  v = saw * (1.0f - fr) + pulse (0.5f) * fr; break;
                    default: v = pulse (0.5f - 0.42f * fr); break;
                }
                c[(size_t) i] = v;
            }
            cycles.push_back (std::move (c));
        }
        return Wavetable::fromCycles (cycles, "Analog-Morph", false);
    }();
    return t.get();
}

void initBuiltinWavetables() { (void) builtins(); (void) analogMorphTable(); }

const juce::StringArray& wavetableNames()
{
    static const juce::StringArray n { "Klassik", juce::String::fromUTF8 ("Obertöne"), "Formant (Vokale)", "Pulsbreite", "Sync-Sweep", "FM-Glocke",
                                       "Digital", "Spektral-Wandel", "Eigene (importiert)" };
    return n;
}

int customWavetableIndex() { return 8; }

const Wavetable* builtinWavetable (int index)
{
    auto& b = builtins();
    return b[(size_t) juce::jlimit (0, (int) b.size() - 1, index)].get();
}

float warpPhase (float t, int mode, float w)
{
    switch (mode)
    {
        case 1: { const float x = t * (1.0f + w * 7.0f); return x - std::floor (x); }
        case 2: return std::pow (t, 1.0f + w * 4.0f);
        case 3: return 1.0f - std::pow (1.0f - t, 1.0f + w * 4.0f);
        case 4: { const float e = 1.0f + 3.0f * w; return t < 0.5f ? 0.5f * std::pow (2.0f * t, e) : 1.0f - 0.5f * std::pow (2.0f * (1.0f - t), e); }
        case 5: { const float n = 64.0f - w * 60.0f; return std::floor (t * n) / n; }
        default: return t;
    }
}
} // namespace ef
