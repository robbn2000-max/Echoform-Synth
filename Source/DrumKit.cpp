#include "DrumKit.h"

namespace ef
{
void DrumEngine::prepare (double sampleRate)
{
    sr = sampleRate; killAll(); ageCounter = 0;
    for (auto& p : position) p.store (-1.0f); for (auto& l : level) l.store (0.0f);
}

void DrumEngine::setPad (int i, const PadSettings& s, SampleData::Ptr sample)
{
    if (sample != smp[(size_t) i]) { for (auto& v : voices) if (v.on && v.pad == i) v.on = false; smp[(size_t) i] = std::move (sample); }
    set[(size_t) i] = s;
}

void DrumEngine::releaseAll() { for (auto& v : voices) if (v.on && set[(size_t) v.pad].gate) v.fadeCoef = std::exp (-1.0f / (0.012f * (float) sr)); }
void DrumEngine::fadeAll (float ms) { for (auto& v : voices) if (v.on) v.fadeCoef = std::exp (-1.0f / (0.001f * ms * (float) sr)); }

void DrumEngine::noteOn (int note, float vel) { for (int i = 0; i < numPads; ++i) if (set[(size_t) i].note == note && smp[(size_t) i] != nullptr) hit (i, vel, true); }
void DrumEngine::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && set[(size_t) v.pad].note == note) { v.held = false; if (set[(size_t) v.pad].gate) v.fadeCoef = std::exp (-1.0f / (0.012f * (float) sr)); }
}

void DrumEngine::hit (int i, float vel, bool held)
{
    const auto& p = set[(size_t) i]; auto* s = smp[(size_t) i].get();
    if (s == nullptr || p.mute || s->audio.getNumSamples() < 32) return;
    if (p.choke > 0) for (auto& v : voices) if (v.on && set[(size_t) v.pad].choke == p.choke) v.fadeCoef = std::exp (-1.0f / (0.004f * (float) sr));
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    const int len = s->audio.getNumSamples(), a = (int) (std::min (p.start, p.end) * (float) len), b = std::max (a + 32, (int) (std::max (p.start, p.end) * (float) len));
    v->on = true; v->held = held; v->pad = i; v->age = ++ageCounter;
    v->inc = std::exp2 (p.tune / 12.0) * s->sampleRate / sr; v->mip = s->mipFor (v->inc);
    v->pos = p.reverse ? std::min (len, b) - 1 : a;
    v->gain = juce::Decibels::decibelsToGain (p.level, -48.0f) * (1.0f - p.vel + p.vel * vel);
    const float x = (p.pan + 1) * 0.5f; v->gl = std::cos (x * 1.5707963f) * 1.4142f; v->gr = std::sin (x * 1.5707963f) * 1.4142f;
    const float at = 0.0002f + 1.5f * p.attack * p.attack * p.attack; v->env = p.attack > 0.001f ? 0.0f : 1.0f; v->aInc = 1.0f / (at * (float) sr);
    v->dCoef = p.decay >= 0.995f ? 1.0f : std::exp (-6.9f / (0.015f * std::pow (400.0f, p.decay) * (float) sr));
    v->fade = 1; v->fadeCoef = 1; v->fl.reset(); v->fr.reset();
    const float f = p.filter;
    if (std::abs (f) > 0.01f) { const float hz = f < 0 ? 18000.0f * std::exp2 (f * 8.0f) : 25.0f * std::exp2 (f * 8.6f); v->fl.set (hz, 0.35f, (float) sr); v->fr.set (hz, 0.35f, (float) sr); }
    hits[(size_t) i].fetch_add (1, std::memory_order_relaxed); level[(size_t) i].store (std::max (0.25f, vel), std::memory_order_relaxed);
}

void DrumEngine::render (float* outL, float* outR, int n)
{
    for (auto& v : voices)
    {
        if (! v.on) continue;
        const auto& p = set[(size_t) v.pad]; auto* s = smp[(size_t) v.pad].get();
        if (s == nullptr) { v.on = false; continue; }
        const int len = s->audio.getNumSamples(), a = (int) (std::min (p.start, p.end) * (float) len), b = std::min (len, std::max (a + 32, (int) (std::max (p.start, p.end) * (float) len)));
        const double sc = SampleData::mipScale (v.mip); const float* L = s->mipData (v.mip, 0); const float* R = s->mipData (v.mip, 1); const int mLen = s->mipLength (v.mip);
        const bool cut = std::abs (p.filter) > 0.01f, drive = p.drive > 0.001f; const float dg = 1 + p.drive * 14, dn = drive ? 1.0f / std::pow (dg, 0.55f) : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const double left = p.reverse ? v.pos - a : b - v.pos;
            if (left <= 0) { v.on = false; break; }
            float x = hermite (L, mLen, v.pos * sc), y = hermite (R, mLen, v.pos * sc);
            v.pos += p.reverse ? -v.inc : v.inc;
            if (left < 48 && b < len) { const float g = (float) (left / 48.0); x *= g; y *= g; }          // cut ends do not click
            if (cut) { float lp, bp, hp; v.fl.process (x, lp, bp, hp); x = p.filter < 0 ? lp : hp; v.fr.process (y, lp, bp, hp); y = p.filter < 0 ? lp : hp; }
            if (drive) { x = fastTanh (x * dg) * dn; y = fastTanh (y * dg) * dn; }
            if (v.env < 1 && v.aInc > 0) { v.env += v.aInc; if (v.env >= 1) { v.env = 1; v.aInc = 0; } } else { v.aInc = 0; v.env *= v.dCoef; }
            v.fade *= v.fadeCoef;
            const float g = v.env * v.fade * v.gain; outL[i] += x * g * v.gl; outR[i] += y * g * v.gr;
            if (v.fade < 1.0e-4f || (v.aInc <= 0 && v.env < 1.0e-5f)) { v.on = false; break; }
        }
        position[(size_t) v.pad].store (v.on ? (float) (v.pos / len) : -1.0f, std::memory_order_relaxed);
    }
}
} // namespace ef
