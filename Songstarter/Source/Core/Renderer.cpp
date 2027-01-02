#include "Renderer.h"
#include "Glide.h"

namespace st
{
juce::uint64 RenderSpec::key() const
{
    juce::uint64 h = 1469598103934665603ull; auto mix = [&h] (juce::int64 v) { h ^= (juce::uint64) v; h *= 1099511628211ull; h ^= h >> 29; }; auto f = [&] (double v) { mix (juce::roundToInt (v * 1000)); };
    mix ((juce::int64) (source != nullptr ? source->id : 0)); f (source != nullptr && source->info.isLoop ? bpm * 10 : 0); f (sr); f (semitones * 10); f (formant); mix (keepFormants); mix (varispeed); mix (reverse); mix (speed); f (quantise); f (swing);
    const auto& s = sculpt; for (float v : { s.rebuild, s.character, s.unison, s.sub, s.bright, s.body, s.noise, s.attack, s.smear }) f (v); mix (s.wave); mix (s.octave); return h == 0 ? 1 : h;
}

Rendered::Ptr render (const RenderSpec& q, Clip::Ptr c, const std::atomic<bool>* cancel)
{
    if (c == nullptr || q.source == nullptr) return nullptr; const auto& in = q.source->info; Rendered::Ptr r = new Rendered(); r->sr = q.sr; r->bpm = q.bpm; r->key = q.key(); const bool loop = in.isLoop && in.bpm > 0;
    const double len = loop ? in.loopSeconds : c->seconds(), speed = std::exp2 ((double) -q.speed); const int n = std::max (1, (int) std::lround (len * c->sr)); Buffer part (2, n); part.clear();
    for (int ch = 0; ch < 2; ++ch) part.copyFrom (ch, 0, c->audio, std::min (ch, c->audio.getNumChannels() - 1), 0, std::min (n, c->length()));
    std::vector<Hit> hits; for (auto& h : in.hits) if (h.time < len - 0.01) hits.push_back (h);
    if (q.reverse) { part.reverse (0, n); std::vector<Hit> m; for (size_t i = hits.size(); i-- > 0;) { auto h = hits[i]; h.time = len - (i + 1 < hits.size() ? hits[i + 1].time : len); m.push_back (h); } hits = std::move (m); }
    StretchSpec s; s.outRate = q.sr; s.semitones = q.semitones; s.formant = q.formant; s.keepFormants = q.keepFormants; s.loop = loop; s.strokes = isDrum (in.role); s.varispeed = q.varispeed && s.strokes;
    double ratio = 1; if (loop) { r->beats = in.beats * speed; s.outSeconds = r->beats * 60.0 / q.bpm; ratio = s.outSeconds / len; } else s.outSeconds = len;
    const float st = q.semitones; if (! loop && isDrum (in.role) && std::abs (st) > 0.001f && q.varispeed)      // a single drum sound: pitch like a record
    { r->audio = resample (part, c->sr / q.sr * std::pow (2.0, st / 12.0)); ratio = std::pow (2.0, -st / 12.0); }
    else
    {
        for (auto& h : hits) s.from.push_back (h.time);
        if (loop && (q.quantise > 0.001f || q.swing > 0.001f)) { std::vector<double> t; for (auto& h : hits) t.push_back (h.time * ratio); s.to = groove (t, q.bpm, s.outSeconds, q.quantise, q.swing); } else for (auto& h : hits) s.to.push_back (h.time * ratio);
        r->audio = stretch (part, c->sr, s, cancel);
    }
    if (cancel != nullptr && cancel->load()) return nullptr;
    if (r->audio.getNumChannels() == 1) { Buffer b (2, r->audio.getNumSamples()); b.copyFrom (0, 0, r->audio, 0, 0, b.getNumSamples()); b.copyFrom (1, 0, r->audio, 0, 0, b.getNumSamples()); r->audio = std::move (b); }
    const int total = r->audio.getNumSamples(); const double spb = loop ? total / r->beats : 1;
    for (size_t i = 0; i < hits.size(); ++i) { Rendered::Slice k; const double t = i < s.to.size() ? s.to[i] : hits[i].time * ratio; k.start = juce::jlimit (0, std::max (0, total - 1), (int) std::lround (t * q.sr)); k.beat = k.start / spb; k.kick = hits[i].kick; k.snare = hits[i].snare; k.strength = hits[i].strength; r->slices.push_back (k); }
    if (r->slices.empty() || ! loop) { const int a = ! loop && ! r->slices.empty() && ! q.reverse ? std::min (r->slices.front().start, (int) (0.05 * q.sr)) : 0; auto first = r->slices.empty() ? Rendered::Slice() : r->slices.front(); first.start = a; first.end = total; first.beat = 0; r->slices.assign (1, first); }
    if (loop && in.hits.size() < 3) { r->slices.clear(); for (double b = 0; b < r->beats - 0.01; b += 1) { Rendered::Slice k; k.beat = b; k.start = (int) std::lround (b * spb); k.strength = 0.5f; r->slices.push_back (k); } }      // nothing to hold on to: slices on the beat
    for (size_t i = 0; i < r->slices.size(); ++i) r->slices[i].end = i + 1 < r->slices.size() ? r->slices[i + 1].start : total;
    return r;
}

struct Renderer::Job : public juce::ThreadPoolJob
{
    Job (Renderer& o, int s, int k, RenderSpec q, std::shared_ptr<std::atomic<bool>> c) : juce::ThreadPoolJob ("render"), owner (o), slot (s), semis (k), spec (std::move (q)), cancel (std::move (c)) {}
    JobStatus runJob() override
    {
        Rendered::Ptr r;
        // a clone has other keys played by the synth itself: the nearest one is used, only the rest is shifted
        auto own = spec; own.semitones += (float) semis; if (own.source != nullptr && ! own.source->tuned.empty()) { const float all = own.semitones; float left = std::abs (all); for (auto& t : spec.source->tuned) if (std::abs (all - (float) t.first) < left - 0.001f) { left = std::abs (all - (float) t.first); own.source = t.second; own.semitones = all - (float) t.first; } }
        if (! cancel->load()) { Clip::Ptr c; { std::lock_guard<std::mutex> l (owner.slotLock[slot]); if (! cancel->load()) c = owner.sculpted (own, cancel.get()); } if (c != nullptr && ! cancel->load()) { auto q = own; r = render (q, c, cancel.get()); if (r != nullptr) { r->key = spec.key(); r->semis = semis; } } }
        if (r != nullptr) for (auto& x : own.source->shots) { auto q = own; q.source = x; q.sculpt.rebuild = 0; if (cancel->load()) break; if (auto c = owner.sculpted (q, cancel.get())) if (auto one = render (q, c, cancel.get())) r->shots.push_back (one); }
        if (r != nullptr && ! cancel->load()) { { std::lock_guard<std::mutex> l (owner.lock); owner.alive.push_back (r); for (auto& x : r->shots) owner.alive.push_back (x); } if (owner.onDone) owner.onDone (slot, semis, r); }
        std::lock_guard<std::mutex> l (owner.lock); auto& e = owner.entries[{ slot, semis }]; if (e.cancel == cancel) e.done = true; --owner.open; owner.idle.notify_all(); return jobHasFinished;
    }
    Renderer& owner; int slot, semis; RenderSpec spec; std::shared_ptr<std::atomic<bool>> cancel;
};

Renderer::Renderer() : pool (juce::ThreadPoolOptions().withNumberOfThreads (juce::jlimit (2, 6, juce::SystemStats::getNumCpus() - 1)).withDesiredThreadPriority (juce::Thread::Priority::low)) {}
Renderer::~Renderer() { { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) if (e.second.cancel != nullptr) *e.second.cancel = true; } wait (20000); pool.removeAllJobs (true, 20000); }

void Renderer::request (int slot, int semis, const RenderSpec& q)
{
    std::shared_ptr<std::atomic<bool>> c;
    { std::lock_guard<std::mutex> l (lock); auto& e = entries[{ slot, semis }]; const auto k = q.key(); if (e.key == k && e.cancel != nullptr && ! *e.cancel) return; if (e.cancel != nullptr) *e.cancel = true; c = std::make_shared<std::atomic<bool>> (false); e.key = k; e.cancel = c; e.done = false; ++open; }
    pool.addJob (new Job (*this, slot, semis, q, c), true);
}
void Renderer::forget (int slot) { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) if (e.first.first == slot) { if (e.second.cancel != nullptr) *e.second.cancel = true; e.second.key = 0; e.second.done = true; } }
bool Renderer::busy (int slot) const { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) if (e.first.first == slot && ! e.second.done) return true; return false; }
bool Renderer::busy() const { std::lock_guard<std::mutex> l (lock); return open > 0; }
bool Renderer::wait (int ms) { std::unique_lock<std::mutex> l (lock); return idle.wait_for (l, std::chrono::milliseconds (ms), [this] { return open == 0; }); }
void Renderer::collect() { std::vector<Rendered::Ptr> gone; { std::lock_guard<std::mutex> l (lock); for (size_t i = 0; i < alive.size();) if (alive[i]->getReferenceCount() == 1) { gone.push_back (std::move (alive[i])); alive.erase (alive.begin() + (long) i); } else ++i; } }

Clip::Ptr Renderer::sculpted (const RenderSpec& q, const std::atomic<bool>* cancel)
{
    const auto& src = q.source; if (src == nullptr || src->clip == nullptr) return nullptr; if (q.sculpt.neutral()) return src->clip;
    { std::lock_guard<std::mutex> l (cacheLock); for (auto& c : cache) if (c.source == src->id && c.p == q.sculpt) { c.used = ++clock; return c.clip; } }
    const int n = src->info.isLoop ? std::max (1024, (int) std::lround (src->info.loopSeconds * src->clip->sr)) : src->clip->length(); Buffer part (src->clip->audio.getNumChannels(), n); part.clear(); for (int c = 0; c < part.getNumChannels(); ++c) part.copyFrom (c, 0, src->clip->audio, c, 0, std::min (n, src->clip->length()));
    // one voice: followed through every glide. Everything else by the notes that were found in it
    Buffer made; bool done = false; if (src->info.isLoop && (src->info.role == Role::bass || src->info.role == Role::lead)) { std::vector<double> strokes; for (auto& h : src->info.hits) strokes.push_back (h.time); done = sculptGlide (part, src->clip->sr, q.sculpt, true, strokes, made, cancel); }
    if (cancel != nullptr && cancel->load()) return nullptr;
    if (! done) { std::vector<Note> notes; if (q.sculpt.needsNotes()) notes = src->notes ([cancel] (float) { return cancel == nullptr || ! cancel->load(); }); if (cancel != nullptr && cancel->load()) return nullptr; made = sculpt (part, src->clip->sr, notes, q.sculpt, src->info.isLoop, src->info.role == Role::bass, cancel); }
    Clip::Ptr c = new Clip (std::move (made), src->clip->sr, src->clip->name); if (cancel != nullptr && cancel->load()) return nullptr;
    std::lock_guard<std::mutex> l (cacheLock); if (cache.size() >= 24) cache.erase (std::min_element (cache.begin(), cache.end(), [] (const Cached& a, const Cached& b) { return a.used < b.used; })); cache.push_back ({ src->id, q.sculpt, c, ++clock }); return c;
}
} // namespace st
