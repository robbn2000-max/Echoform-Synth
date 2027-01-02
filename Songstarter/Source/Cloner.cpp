#include "Processor.h"
#include "Core/Glide.h"
#include "../../Source/PluginProcessor.h"
#include "../../Source/PresetLibrary.h"

namespace st
{
Cloner::Cloner (Processor& p) : proc (p) {}
Cloner::~Cloner() { stopTimer(); endEdit(); if (match != nullptr) match->getMatcher().cancel(); }
EchoformProcessor& Cloner::get (std::unique_ptr<EchoformProcessor>& p) { if (p == nullptr) { p = std::make_unique<EchoformProcessor>(); p->setPlayConfigDetails (0, 2, 48000, 512); p->prepareToPlay (48000, 512); } return *p; }

juce::String Cloner::whyNot (const Source* s)
{
    if (s == nullptr) return T ("Der Platz ist leer."); const auto r = s->info.role; if (! s->info.isLoop) return {};
    if (r == Role::drums) return T ("Teile die Drums zuerst in Kick, Snare und Hi-Hat auf, dann lässt sich jeder Teil einzeln klonen.");
    if (isDrum (r)) return s->info.hits.empty() ? T ("In dieser Aufnahme wurde kein einzelner Schlag gefunden.") : juce::String();
    return r == Role::bass || r == Role::lead ? juce::String() : T ("Durchgehende und mehrstimmige Loops baust du mit „Neu gespielt“ nach. Klonen geht mit einzelnen Schlägen, Bässen und Melodien.");
}

// one clean stroke or note, and the rhythm in which the clone has to play
bool Cloner::cut (Source& s, const Pattern& now, Cut& o, juce::String& e)
{
    e = whyNot (&s); if (e.isNotEmpty()) return false; const auto& a = s.clip->audio; const double sr = o.sr = s.clip->sr; const int n = a.getNumSamples(); int i0 = 0, i1 = std::min (n, (int) (6 * sr)); o.tonal = ! isDrum (s.info.role);
    if (s.info.isLoop && ! o.tonal)
    {
        const auto& h = s.info.hits; float best = -1; for (size_t i = 0; i < h.size(); ++i) { const double end = i + 1 < h.size() ? h[i + 1].time : s.info.loopSeconds, len = end - h[i].time; const float own = s.info.role == Role::kick ? h[i].kick : s.info.role == Role::snare ? h[i].snare : s.info.role == Role::hat ? h[i].hat : 1.0f, v = (0.3f + h[i].strength) * (0.2f + own) * (float) std::min (1.0, 0.3 + len * 2); if (v > best) { best = v; i0 = (int) (h[i].time * sr); i1 = (int) (std::min (end, h[i].time + 2.5) * sr) - (int) (0.004 * sr); } }
        o.pattern = now.on ? now : layerPattern (s, Lane::all); for (auto& q : o.pattern.steps) q.slice = 0;
    }
    else if (s.info.isLoop)
    {
        if (const auto g = trackGlide (a, sr, true); g.sure > 0.72f && g.glides >= 3) { e = T ("Hier gleiten die Töne ineinander. „Neu gespielt“ folgt jedem Übergang und bleibt näher an der Aufnahme."); return false; }
        auto v = s.notes(); std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.start < y.start; }); if (v.empty()) { e = T ("In dieser Aufnahme wurden keine Noten gefunden."); return false; }
        double both = 0, all = 0; for (size_t i = 0; i < v.size(); ++i) { all += v[i].end - v[i].start; if (i + 1 < v.size()) both += std::max (0.0, std::min (v[i].end, v[i + 1].end) - v[i + 1].start - 0.04); } if (both > 0.35 * all) { e = T ("Hier klingen mehrere Töne zugleich. Dafür ist „Neu gespielt“ der bessere Weg."); return false; }
        double best = -1; const Note* pick = nullptr; for (size_t i = 0; i < v.size(); ++i) { const double free = (i + 1 < v.size() ? v[i + 1].start : s.info.loopSeconds) - v[i].start, q = std::min (1.5, std::min (free, v[i].end - v[i].start + 0.1)) * (0.4 + v[i].velocity); if (q > best) { best = q; pick = &v[i]; i0 = (int) (std::max (0.0, v[i].start - 0.004) * sr); i1 = (int) ((v[i].start + std::min (free, std::min (4.0, v[i].end - v[i].start + 0.15))) * sr); } }
        o.pitch = pick->pitch; if (now.on && now.steps.size() > 0) { o.pattern = now; const auto& h = s.info.hits; for (auto& q : o.pattern.steps) { const double at = q.slice < (int) h.size() ? h[(size_t) q.slice].time : 0; const Note* near = &v[0]; for (auto& x : v) if (std::abs (x.start - at) < std::abs (near->start - at)) near = &x; q.semis += near->pitch - o.pitch; q.slice = 0; } }
        else { o.pattern.on = true; o.pattern.beats = std::max (1.0, s.info.beats); const double k = s.info.bpm / 60; for (auto& x : v) { if (std::abs (x.pitch - o.pitch) > 24) continue; o.hold = std::max (o.hold, x.end - x.start); Step q; q.beat = x.start * k; if (q.beat >= o.pattern.beats - 0.01) continue; q.semis = x.pitch - o.pitch; q.velocity = juce::jlimit (0.3f, 1.0f, x.velocity); q.length = (float) std::max (0.1, (x.end - x.start) * k); o.pattern.steps.push_back (q); } }
    }
    else o.pattern = now;
    i0 = juce::jlimit (0, n - 1, i0); i1 = juce::jlimit (i0 + 1, n, i1); if (i1 - i0 < (int) (0.02 * sr)) { e = T ("Der Klang ist zu kurz zum Klonen."); return false; } o.audio.setSize (a.getNumChannels(), i1 - i0); for (int c = 0; c < a.getNumChannels(); ++c) o.audio.copyFrom (c, 0, a, c, i0, i1 - i0); const int f = std::min ((i1 - i0) / 4, (int) (0.006 * sr)); if (i1 < n) o.audio.applyGainRamp (i1 - i0 - f, f, 1, 0); o.peak = o.audio.getMagnitude (0, i1 - i0); if (o.peak < 1e-4f) { e = T ("Der Klang ist zu leise zum Klonen."); return false; } return true;
}

bool Cloner::start (int s, int quality, juce::String& e, std::function<void (juce::String, int)> f)
{
    if (busy()) { e = T ("Es wird schon ein Klang geklont."); return false; } auto src = proc.slot (s).source; e = whyNot (src.get()); if (e.isNotEmpty()) return false; slot = s; from = src; done = std::move (f); started = false; begun = juce::Time::getMillisecondCounter(); const auto now = proc.slot (s).pattern;
    // finding the notes can take a few seconds
    juce::Thread::launch ([this, src, now, quality, ok = std::weak_ptr<bool> (alive)] { auto c = std::make_shared<Cut>(); juce::String err; const bool good = cut (*src, now, *c, err); juce::MessageManager::callAsync ([this, src, c, err, good, quality, ok] { if (ok.expired() || slot < 0 || from != src) return; if (! good) { auto d = std::move (done); slot = -1; from = nullptr; if (d) d (err, 0); return; }
        auto& m = get (match); const auto t = juce::File::createTempFile (".wav"); { juce::WavAudioFormat w; auto o = t.createOutputStream(); std::unique_ptr<juce::AudioFormatWriter> q (o != nullptr ? w.createWriterFor (o.get(), c->sr, (unsigned) c->audio.getNumChannels(), 32, {}, 0) : nullptr); if (q != nullptr) { o.release(); q->writeFromAudioSampleBuffer (c->audio, 0, c->audio.getNumSamples()); } }
        m.resetSynthToDefaults(); juce::String bad; const bool in = m.importReference (t, bad); t.deleteFile(); if (! in) { auto d = std::move (done); slot = -1; from = nullptr; if (d) d (bad, 0); return; } piece = std::move (*c); m.startMatching (quality); started = true; startTimerHz (10); }); });
    return true;
}
void Cloner::cancel() { if (! busy()) return; if (match != nullptr) match->getMatcher().cancel(); slot = -1; from = nullptr; done = nullptr; started = false; }
float Cloner::progress() const { return ! busy() ? 0.0f : ! started ? 0.02f : std::max (0.02f, match->getMatcher().progress()); }

Source::Ptr Cloner::render (const juce::MemoryBlock& patch, int note, double hold, float gain, const Source& like, float wantPeak, const std::set<int>& keys)
{
    auto one = play (patch, note, hold, gain, like, wantPeak); if (one == nullptr) return nullptr; for (int k : keys) if (k != 0 && note + k >= 0 && note + k <= 127) if (auto q = play (patch, note + k, hold, one->patchGain, like, 0)) one->tuned[k] = q; return one;
}
std::set<int> Cloner::keysOf (const Pattern& p) { std::set<int> k; for (auto& s : p.steps) k.insert (s.semis); return k; }
Source::Ptr Cloner::play (const juce::MemoryBlock& patch, int note, double hold, float gain, const Source& like, float wantPeak)
{
    auto& r = get (player); r.setNonRealtime (true); constexpr double sr = 48000; constexpr int bs = 512; r.setStateInformation (patch.getData(), (int) patch.getSize()); r.prepareToPlay (sr, bs); Buffer b (2, bs), all (2, (int) (7 * sr)); all.clear(); juce::MidiBuffer m; for (int i = 0; i < 4; ++i) { b.clear(); m.clear(); r.processBlock (b, m); }
    const int off = (int) (hold * sr); int len = 0, quiet = 0; bool down = true; float peak = 0;
    for (int at = 0; at + bs <= all.getNumSamples(); at += bs)
    {
        b.clear(); m.clear(); if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0); if (down && off < at + bs) { m.addEvent (juce::MidiMessage::noteOff (1, note), juce::jlimit (0, bs - 1, off - at)); down = false; } r.processBlock (b, m); for (int c = 0; c < 2; ++c) all.copyFrom (c, at, b, c, 0, bs);
        const float g = b.getMagnitude (0, bs); peak = std::max (peak, g); if (g > std::max (3e-5f, peak * 1e-4f)) { len = at + bs; quiet = 0; } else if (! down && (quiet += bs) > (int) (0.15 * sr)) break;
    }
    if (len == 0) return nullptr; Buffer o (2, len); const int f = std::min (len, (int) (0.01 * sr)); for (int c = 0; c < 2; ++c) { o.copyFrom (c, 0, all, c, 0, len); o.applyGainRamp (c, len - f, f, 1, 0); } if (wantPeak > 0) gain = wantPeak / std::max (1e-4f, peak); o.applyGain (gain);
    auto q = makeSource (new Clip (std::move (o), sr, like.clip->name), like.clip->name + " one_shot"); q->origin = "clone"; q->file = like.file; q->info.role = like.info.role; q->info.key = like.info.key; q->info.cents = 0; q->patch = patch; q->patchNote = note; q->patchHold = hold; q->patchGain = gain; return q;
}

void Cloner::timerCallback()
{
    if (busy() && started && ! match->getMatcher().running()) finish();
    if (editSlot >= 0)
    {
        if (proc.slot (editSlot).source != editing) { endEdit(); return; } auto v = read(); const auto t = juce::Time::getMillisecondCounter(); if (v != newer) { newer = std::move (v); changedAt = t; }
        if (newer != values && t - changedAt > 250) { values = newer; juce::MemoryBlock m; lab->getStateInformation (m); if (auto q = render (m, editing->patchNote, editing->patchHold, editing->patchGain, *editing, 0, isDrum (editing->info.role) ? std::set<int>() : keysOf (proc.slot (editSlot).pattern))) { q->info.key = editing->info.key; const auto name = proc.slot (editSlot).name; editing = q; proc.setSource (editSlot, q, name, false); } }
    }
    else if (! busy()) stopTimer();
}
void Cloner::finish()
{
    const int s = slot; auto src = from; auto d = std::move (done); slot = -1; from = nullptr; started = false; if (proc.slot (s).source != src) return; auto& m = *match; if (m.getMatcher().results().empty()) { if (d) d (T ("Der Klang ließ sich nicht nachbauen."), 0); return; }
    m.applyMatchResult (0); const int score = m.getMatcher().bestScore(); juce::MemoryBlock patch; m.getStateInformation (patch); const auto& a = m.getReferenceAnalysis(); const double len = piece.audio.getNumSamples() / piece.sr; auto q = render (patch, a.midiNote, piece.tonal ? std::min (4.0, std::max (piece.hold, std::max (0.1, len - 0.1))) : std::min (1.5, len), 1, *src, piece.peak, piece.tonal ? keysOf (piece.pattern) : std::set<int>()); if (q == nullptr) { if (d) d (T ("Der Klang ließ sich nicht nachbauen."), 0); return; }
    proc.setSource (s, q, proc.slot (s).name, false); if (src->info.isLoop) proc.setPattern (s, piece.pattern); proc.params.set (s, pPlay, 2); proc.params.set (s, pRebuild, 0); if (d) d ({}, score);
}

void Cloner::attach (Source& s, const ef::PresetInfo& p) { auto& l = get (player); if (! l.loadLibraryPreset (p)) return; l.getStateInformation (s.patch); s.patchNote = p.note; s.patchHold = p.hold; s.patchGain = 1; }
std::vector<float> Cloner::read() const { std::vector<float> v; for (auto* p : lab->getParameters()) v.push_back (p->getValue()); if (auto* t = lab->tableForIndex (ef::customWavetableIndex())) v.push_back ((float) ((juce::pointer_sized_int) t % 65521)); return v; }
EchoformProcessor* Cloner::edit (int s)
{
    endEdit(); auto src = proc.slot (s).source; if (src == nullptr || src->patch.isEmpty()) return nullptr; auto& l = get (lab); { const juce::SpinLock::ScopedLockType k (live); l.setPlayConfigDetails (0, 2, rate, block); l.prepareToPlay (rate, block); buf.setSize (2, block); } l.setStateInformation (src->patch.getData(), (int) src->patch.getSize()); { const juce::SpinLock::ScopedLockType k (live); liveOn = true; } editSlot = s; editing = src; values = newer = read(); startTimerHz (10); return &l;
}
void Cloner::endEdit() { { const juce::SpinLock::ScopedLockType k (live); liveOn = false; } editSlot = -1; editing = nullptr; }
void Cloner::prepare (double r, int b) { const juce::SpinLock::ScopedLockType k (live); rate = r; block = std::max (64, b); if (lab != nullptr) { lab->setPlayConfigDetails (0, 2, rate, block); lab->prepareToPlay (rate, block); buf.setSize (2, block); } }
void Cloner::play (juce::AudioBuffer<float>& out, int n)
{
    const juce::SpinLock::ScopedTryLockType k (live); if (! k.isLocked() || ! liveOn || out.getNumChannels() < 2) return; juce::MidiBuffer none;
    for (int at = 0; at < n; at += block) { const int c = std::min (block, n - at); Buffer b (buf.getArrayOfWritePointers(), 2, c); b.clear(); lab->processBlock (b, none); for (int ch = 0; ch < 2; ++ch) out.addFrom (ch, at, b, ch, 0, c); none.clear(); }
}
} // namespace st
