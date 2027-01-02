#include "Common.h"

namespace st
{
std::vector<float> toMono (const Buffer& b)
{
    std::vector<float> m ((size_t) b.getNumSamples(), 0.0f); const int ch = b.getNumChannels(); if (ch == 0) return m;
    for (int c = 0; c < ch; ++c) { const auto* p = b.getReadPointer (c); for (size_t i = 0; i < m.size(); ++i) m[i] += p[i]; }
    for (auto& v : m) v /= (float) ch;
    return m;
}

namespace
{
double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-14 * s) break; } return s; }

struct Sinc
{
    static constexpr int phases = 512; int half; std::vector<float> table;      // (phases + 1) rows of 2 * half taps
    explicit Sinc (double speed)
    {
        const double cut = speed > 1.0 ? 0.965 / speed : 0.965; half = (int) std::ceil (32.0 / cut); const double beta = 9.5, i0 = bessel0 (beta);
        table.resize ((size_t) ((phases + 1) * 2 * half));
        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0; auto* row = &table[(size_t) (p * 2 * half)];
            for (int k = 0; k < 2 * half; ++k)
            {
                const double x = (double) (k - half + 1) - (double) p / phases, w = x / half;
                const double v = std::abs (w) >= 1 ? 0.0 : (std::abs (x) < 1e-9 ? cut : std::sin (juce::MathConstants<double>::pi * cut * x) / (juce::MathConstants<double>::pi * x)) * bessel0 (beta * std::sqrt (1 - w * w)) / i0;
                row[k] = (float) v; sum += v;
            }
            for (int k = 0; k < 2 * half; ++k) row[k] = (float) (row[k] / sum);
        }
    }
    void run (const float* in, int n, float* out, int outLen, double speed) const
    {
        for (int i = 0; i < outLen; ++i)
        {
            const double pos = i * speed; const auto base = (juce::int64) std::floor (pos); const double f = (pos - (double) base) * phases; const int p = (int) f; const float u = (float) (f - p);
            const auto* a = &table[(size_t) (p * 2 * half)]; const auto* b = a + 2 * half; const juce::int64 first = base - half + 1;
            float s = 0, t = 0; const int k0 = (int) std::max<juce::int64> (0, -first), k1 = (int) std::min<juce::int64> (2 * half, n - first);
            for (int k = k0; k < k1; ++k) { const float x = in[first + k]; s += x * a[k]; t += x * b[k]; }
            out[i] = s + (t - s) * u;
        }
    }
};
}

Buffer resample (const Buffer& in, double speed, int outLen)
{
    const int n = in.getNumSamples(); if (outLen < 0) outLen = (int) std::lround (n / speed);
    if (std::abs (speed - 1.0) < 1e-9 && outLen == n) return in;
    Buffer out (in.getNumChannels(), outLen); const Sinc s (speed);
    for (int c = 0; c < in.getNumChannels(); ++c) s.run (in.getReadPointer (c), n, out.getWritePointer (c), outLen, speed);
    return out;
}

std::vector<float> resampleMono (const std::vector<float>& in, double speed)
{
    if (std::abs (speed - 1.0) < 1e-9) return in;
    std::vector<float> out ((size_t) std::lround ((double) in.size() / speed)); Sinc (speed).run (in.data(), (int) in.size(), out.data(), (int) out.size(), speed); return out;
}

Stft::Stft (int order, int overlap) : size (1 << order), hop (size / overlap), bins (size / 2 + 1), lead (overlap / 2), fft (order), win ((size_t) size), tmp ((size_t) size * 2)
{
    for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
    norm = 1.0f / (0.375f * (float) overlap);                       // sum of the squared windows
}

void Stft::forward (const float* x, int n, int frame, std::complex<float>* out)
{
    std::fill (tmp.begin(), tmp.end(), 0.0f); const int start = centre (frame) - size / 2;
    for (int i = std::max (0, -start), e = std::min (size, n - start); i < e; ++i) tmp[(size_t) i] = x[start + i] * win[(size_t) i];
    fft.performRealOnlyForwardTransform (tmp.data(), true); auto* c = reinterpret_cast<std::complex<float>*> (tmp.data());
    std::copy (c, c + bins, out);
}

void Stft::inverseAdd (std::complex<float>* spec, int frame, float* y, int n)
{
    auto* c = reinterpret_cast<std::complex<float>*> (tmp.data()); std::copy (spec, spec + bins, c); c[0] = c[0].real(); c[bins - 1] = c[bins - 1].real();
    for (int k = bins; k < size; ++k) c[k] = std::conj (c[size - k]);
    fft.performRealOnlyInverseTransform (tmp.data()); const int start = centre (frame) - size / 2;
    for (int i = std::max (0, -start), e = std::min (size, n - start); i < e; ++i) y[start + i] += tmp[(size_t) i] * win[(size_t) i] * norm;
}
} // namespace st
