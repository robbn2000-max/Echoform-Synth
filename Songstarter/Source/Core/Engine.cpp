#include "Engine.h"

namespace st
{
void Slot::prepare (double rate, int block)
{
    sr = rate; fx.prepare (rate, block); tl.assign ((size_t) block, 0); tr.assign ((size_t) block, 0); for (auto& r : ring) r.assign ((size_t) (rate * 2.1), 0.0f); events.reserve (256); fired.reserve (256);
    gainL.reset (rate, 0.02); gainR.reset (rate, 0.02); cut.reset (rate, 0.03); reset();
}
void Slot::reset()
{
    for (auto& l : loops) { l.on = false; for (auto& r : l.rd) { r.on = false; r.r = nullptr; } l.playing = nullptr; l.rhythm = nullptr; } for (auto& s : shots) { s.on = false; s.rd.on = false; s.rd.r = nullptr; } events.clear(); fired.clear(); fx.reset(); svf[0].reset(); svf[1].reset();
    snap = true; duckNow = 1; duckT = 1 << 30; stutWet = 0; lastBeat = -1; active = false; position = -1;
}
void Slot::set (int semis, Rendered::Ptr r) { if (semis < -24 || semis > 24) return; Rendered::Ptr old; { const juce::SpinLock::ScopedLockType l (swap); old = next[semis + 24]; next[semis + 24] = r; if (semis == 0 && r != nullptr) for (int i = 0; i < 49; ++i) if (next[i] != nullptr && next[i]->key != r->key) next[i] = nullptr; fresh = true; } }
void Slot::set (Steps::Ptr s) { Steps::Ptr old; const juce::SpinLock::ScopedLockType l (swap); old = nextSteps; nextSteps = s; fresh = true; }
void Slot::clear() { const juce::SpinLock::ScopedLockType l (swap); for (auto& r : next) r = nullptr; nextSteps = nullptr; fresh = true; }
bool Slot::has (int semis, juce::uint64 key) const { const juce::SpinLock::ScopedLockType l (swap); const auto& r = next[semis + 24]; return r != nullptr && r->key == key; }
Rendered::Ptr Slot::current() const { const juce::SpinLock::ScopedLockType l (swap); return next[24]; }

void Slot::begin()
{
    events.clear(); fired.clear(); const juce::SpinLock::ScopedTryLockType l (swap); if (! l.isLocked() || ! fresh) return; fresh = false; for (int i = 0; i < 49; ++i) now[i] = next[i]; steps = nextSteps;      // the renderer holds on to everything, so nothing is freed here
}
void Slot::noteOn (int note, float v, int at) { if (events.size() < events.capacity()) events.push_back ({ at, note, v, true }); }
void Slot::noteOff (int note, int at) { if (events.size() < events.capacity()) events.push_back ({ at, note, 0, false }); }
void Slot::allOff() { for (auto& l : loops) if (! l.locked) l.ending = true; for (auto& s : shots) s.held = false; }

void Slot::read (Reader& q, float* l, float* r, int n)
{
    if (! q.on || q.r == nullptr) { q.on = false; return; } const auto& a = q.r->audio; const int len = a.getNumSamples(); const float *x = a.getReadPointer (0), *y = a.getReadPointer (1); const bool whole = q.rate == 1.0 && q.pos == std::floor (q.pos);
    for (int i = 0; i < n; ++i)
    {
        if (q.left == 0) { q.dg = -1.0f / (float) std::max (1.0, 0.004 * sr); q.left = -1; } else if (q.left > 0) --q.left;
        if (q.dg != 0) { q.g += q.dg; if (q.g >= 1) { q.g = 1; q.dg = 0; } else if (q.g <= 0) { q.on = false; return; } }
        int k = (int) q.pos; if (k >= len) { if (! q.wrap) { q.on = false; return; } q.pos -= len; k = (int) q.pos; if (k >= len) { q.pos = 0; k = 0; } }
        const float g = q.g * q.amp;
        if (whole) { l[i] += g * x[k]; r[i] += g * y[k]; }
        else
        {
            const float f = (float) (q.pos - k); auto at = [&] (const float* d, int j) { if (j < 0) return q.wrap ? d[j + len] : 0.0f; if (j >= len) return q.wrap ? d[j - len] : 0.0f; return d[j]; };
            auto h = [&] (const float* d) { const float xm = at (d, k - 1), x0 = d[k], x1 = at (d, k + 1), x2 = at (d, k + 2), c = (x1 - xm) * 0.5f, v = x0 - x1, w = c + v, aa = w + v + (x2 - x0) * 0.5f, b = w + aa; return ((aa * f - b) * f + c) * f + x0; };
            l[i] += g * h (x); r[i] += g * h (y);
        }
        q.pos += q.rate;
    }
}

Slot::Reader& Slot::startReader (Loop& p, Rendered::Ptr r, double pos, double rate, int fade)
{
    Reader* q = nullptr; for (auto& c : p.rd) { if (! c.on && q == nullptr) q = &c; if (c.on && c.dg >= 0) c.dg = -1.0f / (float) std::max (1, fade); } if (q == nullptr) q = &p.rd[0];
    q->r = r; const int len = r->audio.getNumSamples(); q->pos = len > 0 ? std::fmod (std::max (0.0, pos), (double) len) : 0; q->rate = rate; q->g = fade <= 1 ? 1.0f : 0.0f; q->dg = fade <= 1 ? 0.0f : 1.0f / (float) fade; q->amp = 1; q->left = -1; q->wrap = true; q->on = true; return *q;
}

Rendered::Ptr Slot::bestFor (int semis, double& rate)
{
    const int i = juce::jlimit (-24, 24, semis); rate = std::exp2 ((semis - i) / 12.0); if (now[i + 24] != nullptr) return now[i + 24]; if (onWant) onWant (i); rate = std::exp2 (semis / 12.0); return now[24];
}

Slot::Shot* Slot::strike (const Rendered::Ptr& r, int slice, double rate, float gain, int offset, float seconds, int note, const LiveParams& p, bool choke)
{
    if (r == nullptr || r->slices.empty()) return nullptr; const auto& k = r->slices[(size_t) (juce::jmax (0, slice) % (int) r->slices.size())];
    if (choke) for (auto& s : shots) if (s.on && s.wait < offset + 1 && s.rd.dg >= 0 && ! (s.rd.left >= 0 && s.rd.left < offset)) s.rd.left = offset - std::max (0, s.wait);
    Shot* q = nullptr; for (auto& s : shots) if (! s.on) { q = &s; break; } if (q == nullptr) q = &shots[order++ & 15];
    q->on = true; q->joins = nullptr; q->wait = offset; q->note = note; q->held = note >= 0; q->gain = gain; q->env = 1; auto& d = q->rd; d.r = r; d.pos = k.start; d.rate = rate; d.wrap = false; d.on = true; d.amp = 1; const int pre = (int) (0.001 * p.attack * sr); d.g = pre > 1 ? 0.0f : 1.0f; d.dg = pre > 1 ? 1.0f / (float) pre : 0.0f;
    const int avail = (int) ((k.end - k.start) / rate); d.left = k.end >= r->audio.getNumSamples() && r->beats <= 0 ? -1 : std::max (1, avail - (int) (0.004 * sr)); if (seconds > 0) d.left = d.left < 0 ? (int) (seconds * sr) : std::min (d.left, (int) (seconds * sr));
    // "length": how long the stroke lasts before it is faded out
    const float full = 1.6f, hold = p.length >= 0.995f ? 1.0e9f : 0.012f + p.length * p.length * full; q->hold = hold > 1.0e6f ? (1 << 30) : (int) (hold * 0.45f * sr); q->fall = std::exp (-1.0f / (float) (std::max (0.004f, hold * 0.25f) * sr));
    float kick = k.kick, snare = k.snare; if (fired.size() < fired.capacity()) fired.push_back ({ offset, kick, snare }); strokes.fetch_add (1); lastSlice = slice; return q;
}

void Slot::runLoop (Loop& p, float* l, float* r, int n, const LiveParams& v, const Clock& c)
{
    double rate = 1; auto want = bestFor (p.semis, rate); if (want == nullptr) { p.playing = nullptr; p.on = false; return; }
    if (want->beats <= 0 && p.rhythm == nullptr && steps == nullptr) return;
    const int xf = (int) (0.02 * sr), hopFade = (int) (0.003 * sr); int done = p.start; p.start = 0; const double beats = steps != nullptr ? steps->beats : want->beats, perSample = c.bpm / 60.0 / sr; if (beats <= 0) return;
    if (p.rhythm != steps) { for (auto& t : shots) if (t.joins == &p) { t.joins = nullptr; t.rd.left = std::max (1, std::min (t.rd.left, 64)); } p.rhythm = steps; if (steps != nullptr) for (auto& q : p.rd) if (q.on) q.dg = -1.0f / (float) xf; p.playing = nullptr; p.slice = -1; }
    // the recording fits the tempo exactly once it is rendered; until then (or while the tempo moves) it is played stroke by stroke
    const double tempo = want->bpm > 0 ? c.bpm / want->bpm : 1, off = std::abs (tempo - 1); const bool hop = std::abs (rate - 1) > 1e-6 || off > 0.004; const double speed = hop ? rate : (off < 1e-7 ? 1.0 : tempo), spb = want->beats > 0 ? want->audio.getNumSamples() / want->beats : 0;
    while (done < n)
    {
        if (p.beat >= beats - 1e-9) { p.beat = std::max (0.0, p.beat - beats); p.slice = -1; }
        int chunk = n - done;
        if (steps != nullptr)
        {
            const auto& s = steps->steps;
            // a step on the recording's own place means exactly that sample
            auto place = [&] (int k) { const double x = s[(size_t) k].beat; const int j = s[(size_t) k].slice; if (want->beats > 0 && j >= 0 && j < (int) want->slices.size()) { const double y = want->slices[(size_t) j].beat; if (std::abs (x - y) < 1.6 * perSample) return y; } return x; };
            int i = p.slice + 1; if (p.slice < 0 && p.beat > 0.001) while (i < (int) s.size() && place (i) < p.beat - perSample * 1.01) ++i;
            // strokes that follow each other as in the recording run through without a seam, so an unchanged rhythm is the recording itself
            auto follows = [&] (const Rendered& w, int a, int b)
            {
                const auto &q = s[(size_t) a], &m = s[(size_t) b]; const int n2 = (int) w.slices.size(); if (q.over || m.over || w.beats <= 0 || n2 == 0 || v.length < 0.995f || v.attack > 1 || q.length > 0 || m.length > 0 || q.semis != m.semis || std::abs (q.velocity - m.velocity) > 0.002f || q.slice >= n2 || m.slice >= n2 || m.slice != (q.slice + 1) % n2) return false;
                double have = w.slices[(size_t) m.slice].beat - w.slices[(size_t) q.slice].beat, need = m.beat - q.beat; if (have <= 0) have += w.beats; if (need <= 0) need += beats; return std::abs (have - need) < 1.6 * perSample;
            };
            while (i < (int) s.size() && place (i) <= p.beat + perSample * 0.5)
            {
                const auto& q = s[(size_t) i]; double rr = 1; int sl = q.slice; auto single = [&sl] (Rendered::Ptr& x) { if (x != nullptr && sl >= kShot && ! x->shots.empty()) { x = x->shots[(size_t) (sl - kShot) % x->shots.size()]; sl = 0; } };
                if (q.over) { if (auto t = bestFor (p.semis + q.semis, rr)) { single (t); strike (t, sl, rr, q.velocity * 1.25f * p.vel, done, q.length > 0 ? (float) (q.length * 60.0 / c.bpm) : 0.0f, -1, v, false); lastSlice = q.slice; } ++i; continue; } auto b = bestFor (p.semis + q.semis, rr); single (b); const bool on = b != nullptr && ! hop && off < 1e-5 && rr == 1.0 && follows (*b, i, (i + 1) % (int) s.size()); Shot* before = nullptr; for (auto& t : shots) if (t.on && t.joins == &p) before = &t;
                if (before != nullptr && before->rd.r == b && b != nullptr && rr == 1.0)
                {
                    const auto& k = b->slices[(size_t) (sl % (int) b->slices.size())]; const int slack = (int) (0.004 * sr); before->rd.left = on ? k.end - k.start + done + slack * 2 : std::max (1, k.end - k.start - slack + done); before->joins = on ? &p : nullptr;
                    if (fired.size() < fired.capacity()) fired.push_back ({ done, k.kick, k.snare }); strokes.fetch_add (1); lastSlice = q.slice;
                }
                else { for (auto& t : shots) t.joins = t.joins == &p ? nullptr : t.joins; Shot* made = strike (b, sl, rr, q.velocity * 1.25f * p.vel, done, q.length > 0 ? (float) (q.length * 60.0 / c.bpm) : 0.0f, -1, v, true); lastSlice = q.slice; if (made != nullptr && on) { made->joins = &p; made->rd.wrap = true; made->rd.left += (int) (0.012 * sr); } }
                ++i;
            }
            p.slice = i - 1; const double to = i < (int) s.size() ? place (i) : beats; chunk = std::min (chunk, std::max (1, (int) std::ceil ((to - p.beat) / perSample - 1e-6)));
        }
        else
        {
            const auto& s = want->slices; int i = p.slice; while (i + 1 < (int) s.size() && s[(size_t) i + 1].beat <= p.beat + perSample * 0.5) ++i; const bool crossed = i != p.slice && i >= 0 && std::abs (s[(size_t) i].beat - p.beat) < 2 * perSample; bool change = p.playing != want || hop != p.hop;
            if (! change && ! hop) for (auto& q : p.rd) if (q.on && q.dg >= 0 && q.r == want && q.rate != speed) { if (speed == 1.0) change = true; else q.rate = speed; }      // along with a tempo that glides, and back to the exact samples once it rests
            if (change) { const bool start = p.playing == nullptr; p.playing = want; p.hop = hop; double pos = p.beat * spb; if (hop && i >= 0) pos = s[(size_t) i].start + (pos - s[(size_t) i].start) * speed / tempo; if (! hop && speed == 1.0) pos = std::round (pos); auto& q = startReader (p, want, pos, speed, start ? (p.env > 0 || p.beat > 0.002 ? hopFade : 1) : xf); if (hop && i >= 0) q.left = std::max (1, (int) ((s[(size_t) i].end - pos) / speed)); }
            else if (crossed && hop) { auto& q = startReader (p, want, s[(size_t) i].start, speed, hopFade); q.left = std::max (1, (int) ((s[(size_t) i].end - s[(size_t) i].start) / speed) - hopFade); }
            if (crossed) { p.gate = 1; p.gateHold = 0; if (fired.size() < fired.capacity()) fired.push_back ({ done, s[(size_t) i].kick, s[(size_t) i].snare }); strokes.fetch_add (1); lastSlice = i; }
            p.slice = i; const double to = i + 1 < (int) s.size() ? s[(size_t) i + 1].beat : beats; chunk = std::min (chunk, std::max (1, (int) std::ceil ((to - p.beat) / perSample - 1e-6)));
            float *a = tl.data(), *b = tr.data(); std::fill (a, a + chunk, 0.0f); std::fill (b, b + chunk, 0.0f); for (auto& q : p.rd) if (q.on) read (q, a, b, chunk);
            const float up = v.attack > 1 ? 1.0f / (float) (0.001 * v.attack * sr) : 1.0f, down = 1.0f / (float) (0.012 * sr), hold = 0.012f + v.length * v.length * 1.6f, fall = std::exp (-1.0f / (float) (std::max (0.004f, hold * 0.25f) * sr)); const int holdN = v.length >= 0.995f ? (1 << 30) : (int) (hold * 0.45f * sr);
            for (int k = 0; k < chunk; ++k)
            {
                p.env = p.ending ? std::max (0.0f, p.env - down) : std::min (1.0f, p.env + up); if (++p.gateHold > holdN) p.gate *= fall; else if (holdN == (1 << 30)) p.gate = 1; const float g = p.env * p.gate * p.vel; l[done + k] += a[k] * g; r[done + k] += b[k] * g;
            }
        }
        p.beat += chunk * perSample; done += chunk; if (p.ending && (steps != nullptr || p.env <= 0)) { p.on = false; for (auto& q : p.rd) q.on = false; return; }
    }
}

void Slot::render (float* l, float* r, int n, const LiveParams& v, const Clock& c)
{
    std::fill (l, l + n, 0.0f); std::fill (r, r + n, 0.0f); auto& song = loops[2]; const auto base = now[24];
    // ---- along with the song
    const bool can = base != nullptr && (base->beats > 0 || steps != nullptr), go = v.follow && v.on && c.running && can;
    if (go)
    {
        const double beats = steps != nullptr ? steps->beats : base->beats; double at = std::fmod (c.ppq, beats); if (at < 0) at += beats;
        double d = at - song.beat; if (d > beats / 2) d -= beats; if (d < -beats / 2) d += beats; const double tol = (steps != nullptr ? 24.0 : 6.0) * c.bpm / 60.0 / sr;
        if (! song.on || song.ending) { song.on = true; song.ending = false; song.locked = true; song.vel = 1; song.semis = 0; song.beat = at; song.slice = -1; song.playing = nullptr; song.env = 0; song.gate = 1; song.gateHold = 0; }
        else if (std::abs (d) > tol) { song.beat = at; song.slice = -1; song.playing = nullptr; }       // the song jumped
    }
    else if (song.on) song.ending = true;
    // ---- keys
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.at < b.at; });
    for (auto& e : events)
    {
        if (e.on)
        {
            if (base == nullptr) continue; const float vel = 1 - v.velocity + v.velocity * e.vel; const bool loops2 = base->beats > 0 || steps != nullptr;
            if (v.play == Play::loop && loops2)
            {
                auto& p = loops[loops[0].on && ! loops[0].ending ? (loops[1].on && ! loops[1].ending ? (order++ & 1) : 1) : 0]; for (auto& q : p.rd) q.on = false;
                p.on = true; p.ending = false; p.locked = false; p.note = e.note; p.semis = e.note - 60; p.vel = vel; p.beat = 0; p.slice = -1; p.playing = nullptr; p.env = 0; p.gate = 1; p.gateHold = 0; p.start = e.at;
            }
            else if (v.play == Play::slices) { if (e.note >= 36) strike (base, e.note - 36, 1.0, vel, e.at, 0, e.note, v, true); }
            else { double rate = 1; auto b = bestFor (e.note - 60, rate); strike (b, 0, rate, vel, e.at, 0, e.note, v, false); }
        }
        else { for (int i = 0; i < 2; ++i) if (loops[i].on && loops[i].note == e.note) loops[i].ending = true; for (auto& s : shots) if (s.on && s.note == e.note && s.held) { s.held = false; if (v.play == Play::keys && s.rd.dg >= 0) s.rd.left = s.rd.left < 0 ? e.at + (int) (0.03 * sr) : std::min (s.rd.left, e.at + (int) (0.03 * sr)); } }
    }
    for (auto& p : loops) if (p.on) runLoop (p, l, r, n, v, c);
    for (auto& s : shots) if (s.on)
    {
        if (s.wait >= n) { s.wait -= n; continue; } const int from = std::max (0, s.wait), m = n - from; s.wait = 0; float *a = tl.data(), *b = tr.data(); std::fill (a, a + m, 0.0f); std::fill (b, b + m, 0.0f); read (s.rd, a, b, m);
        for (int i = 0; i < m; ++i) { if (s.hold > 0) { if (s.hold < (1 << 29)) --s.hold; } else s.env *= s.fall; const float g = s.gain * s.env; l[from + i] += a[i] * g; r[from + i] += b[i] * g; } if (! s.rd.on || s.env < 1.0e-4f) { s.on = false; s.rd.on = false; }
    }
    const Loop* shown = loops[0].on ? &loops[0] : loops[1].on ? &loops[1] : song.on ? &song : nullptr; beatNow = shown != nullptr ? shown->beat : c.ppq; float pos = -1;
    if (shown != nullptr) { const double b = steps != nullptr ? steps->beats : base != nullptr ? base->beats : 0; if (b > 0) pos = (float) (shown->beat / b); } else for (auto& s : shots) if (s.on && s.rd.r != nullptr) pos = (float) (s.rd.pos / std::max (1, s.rd.r->audio.getNumSamples()));
    position = pos; active = shown != nullptr; for (auto& s : shots) active = active || s.on;
}

void Slot::effects (float* l, float* r, int n, const LiveParams& v, const Clock& c, const std::vector<Trigger>& duckers)
{
    // ---- stutter: in the last part of every bar the first fragment repeats
    if (v.stutter > 0 && v.stutterPart > 0.001f)
    {
        const double per = c.bpm / 60.0 / sr; const int len = juce::jlimit (32, (int) ring[0].size() - 1, (int) (kStutters[juce::jlimit (1, 5, v.stutter)] / per)); const int fade = std::min (len / 4, (int) (0.002 * sr)); double beat = std::fmod (beatNow - n * per, 4.0); if (beat < 0) beat += 4;
        const double from = 4.0 * (1 - v.stutterPart) - 1e-6;
        for (int i = 0; i < n; ++i)
        {
            const bool in = beat >= from; if (in && stutWet == 0) { rec = 0; stutWet = 1; } if (! in) stutWet = 0;
            if (stutWet > 0)
            {
                if (rec < len) { ring[0][(size_t) rec] = l[i]; ring[1][(size_t) rec] = r[i]; }
                else { const int k = rec % len; float g = 1; if (k < fade) g = (float) k / (float) fade; else if (k > len - fade) g = (float) (len - k) / (float) fade; l[i] = ring[0][(size_t) k] * g; r[i] = ring[1][(size_t) k] * g; }
                ++rec;
            }
            beat += per; if (beat >= 4) { beat -= 4; stutWet = 0; }
        }
    }
    else stutWet = 0;
    // ---- filter
    if (v.filter > 0)
    {
        cut.setTargetValue (std::log2 (juce::jlimit (20.0f, 20000.0f, v.cutoff))); if (snap) cut.setCurrentAndTargetValue (cut.getTargetValue());
        for (int i = 0; i < n; i += 16) { const int m = std::min (16, n - i); const float f = std::exp2 (cut.skip (m)); float a, b, h; for (int q = 0; q < 2; ++q) { svf[q].set (std::min (f, (float) sr * 0.45f), v.reso, (float) sr); auto* d = q == 0 ? l : r; for (int k = i; k < i + m; ++k) { svf[q].process (d[k], a, b, h); d[k] = v.filter == 1 ? a : v.filter == 2 ? h : b; } } }
    }
    const float peakIn = std::max (juce::FloatVectorOperations::findMaximum (l, n), -juce::FloatVectorOperations::findMinimum (l, n)) + std::max (juce::FloatVectorOperations::findMaximum (r, n), -juce::FloatVectorOperations::findMinimum (r, n));
    if (peakIn > 1.0e-7f || ! fx.isIdle()) { float* d[2] { l, r }; juce::AudioBuffer<float> b (d, 2, n); fx.process (b, v.fx, c.bpm, c.running ? c.ppq : -1.0); }
    // ---- level, place, room for the kick
    const float g = v.on ? gainOf (v.level) : 0.0f; gainL.setTargetValue (g * std::min (1.0f, 1 - v.pan)); gainR.setTargetValue (g * std::min (1.0f, 1 + v.pan)); if (snap) { gainL.setCurrentAndTargetValue (gainL.getTargetValue()); gainR.setCurrentAndTargetValue (gainR.getTargetValue()); snap = false; }
    const int att = std::max (8, (int) (0.0015 * sr)), rel = std::max (64, (int) (0.001 * v.duckRelease * sr)), hold = rel / 6; size_t k = 0; float top = 0; const bool duck = v.duckBy > 0 && v.duck > 0.001f;
    for (int i = 0; i < n; ++i)
    {
        while (k < duckers.size() && duckers[k].at <= i) { duckT = 0; duckFrom = duckNow; ++k; } float d = 1;
        if (duck && duckT < att + hold + rel) { const float low = 1 - v.duck; if (duckT < att) d = duckFrom + (std::min (duckFrom, low) - duckFrom) * (float) duckT / (float) att; else if (duckT < att + hold) d = low; else { const float u = (float) (duckT - att - hold) / (float) rel; d = low + (1 - low) * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * u)); } ++duckT; } duckNow = d;
        l[i] *= gainL.getNextValue() * d; r[i] *= gainR.getNextValue() * d; top = std::max (top, std::max (std::abs (l[i]), std::abs (r[i])));
    }
    ducked = 1 - duckNow; meter = std::max (top, meter.load() * std::exp (-(float) n / (float) (0.25 * sr)));
}

// ================================================================================================================ all sixteen
void Engine::prepare (double rate, int block) { sr = rate; maxBlock = block; work.setSize (2 * kSlots, block); duckers.reserve (512); for (auto& s : slots) s.prepare (rate, block); audition.prepare (rate, block); ppq = 0; }

void Engine::process (float* const* main, float* const (*single)[2], int n, const juce::MidiBuffer& midi, const LiveParams* p, const Clock& host)
{
    Clock c = host; if (! host.running && preview) { const double at = previewAt.exchange (-1); if (at >= 0) ppq = at; c.running = true; c.ppq = ppq; ppq += n / sr * host.bpm / 60.0; } songBeat = c.ppq; running = c.running;
    for (auto& s : slots) s.begin();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage(); const int ch = msg.getChannel() - 1; if (ch < 0) continue; const int at = juce::jlimit (0, n - 1, m.samplePosition);
        if (msg.isNoteOnOrOff())
        {
            const int note = msg.getNoteNumber(); const bool on = msg.isNoteOn(); const float v = msg.getFloatVelocity(); if (on && note > kSlots && ! mute[ch].load()) chroma[note % 12].fetch_add (1);      // a key that only starts a loop or a drum says nothing about the music
            auto send = [&] (int s, int key) { if (on) slots[s].noteOn (key, v, at); else slots[s].noteOff (key, at); };
            if (note == 0) for (int s = 0; s < kSlots; ++s) send (s, 60); else if (note <= kSlots) send (note - 1, 60); else send (ch, note);      // lowest key: everything; the next sixteen: one slot each
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) slots[ch].allOff();
    }
    bool solo = false; for (int i = 0; i < kSlots; ++i) solo = solo || p[i].solo;
    for (int i = 0; i < kSlots; ++i) slots[i].render (work.getWritePointer (2 * i), work.getWritePointer (2 * i + 1), n, p[i], c);
    for (int c2 = 0; c2 < 2; ++c2) std::fill (main[c2], main[c2] + n, 0.0f);
    for (int i = 0; i < kSlots; ++i)
    {
        auto v = p[i]; if (solo && ! v.solo) v.on = false; duckers.clear(); auto take = [&] (int from, bool snare, bool all) { if (from != i) for (auto& t : slots[from].triggers()) if ((all || t.kick > 0.4f || (snare && t.snare > 0.4f)) && duckers.size() < duckers.capacity()) duckers.push_back (t); };
        if (v.duckBy == 1 || v.duckBy == 2) { for (int k = 0; k < kSlots; ++k) if (p[k].on) take (k, v.duckBy == 2, false); } else if (v.duckBy >= 3) take (v.duckBy - 3, true, true);
        if (duckers.size() > 1) std::sort (duckers.begin(), duckers.end(), [] (const Slot::Trigger& a, const Slot::Trigger& b) { return a.at < b.at; });
        float *l = work.getWritePointer (2 * i), *r = work.getWritePointer (2 * i + 1); slots[i].effects (l, r, n, v, c, duckers);
        float* const* to = single != nullptr && single[i][0] != nullptr ? single[i] : main; juce::FloatVectorOperations::add (to[0], l, n); juce::FloatVectorOperations::add (to[1], r, n);      // a slot with an output of its own leaves the main mix
    }
    // the browser: a loop joins the song on the beat while it runs
    audition.begin(); const int cmd = auditionStart.exchange (0); if (cmd != 0) { audition.allOff(); audition.noteOff (60, 0); auditioning = cmd > 0; if (cmd > 0) auditionNew = true; }
    LiveParams v; v.follow = auditioning && c.running; v.fx.reverbMix = 0; v.velocity = 0; if (auditioning && auditionNew && audition.current() != nullptr) { auditionNew = false; if (! c.running || audition.current()->beats <= 0) audition.noteOn (60, 1, 0); }
    if (auditioning || audition.sounding()) { float *l = work.getWritePointer (0), *r = work.getWritePointer (1); audition.render (l, r, n, v, c); const float g = auditionLevel; for (int i = 0; i < n; ++i) { main[0][i] += g * l[i]; main[1][i] += g * r[i]; } }
}
} // namespace st
