#include "Library.h"
#include "../../Source/PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace st
{
#ifndef SONGSTARTER_NO_EDITOR
juce::AudioProcessorEditor* makeEditor (Processor&);
#endif

juce::AudioProcessor::BusesProperties Processor::buses()
{
    BusesProperties b; b = b.withInput ("Mithören", juce::AudioChannelSet::stereo(), false).withOutput ("Songstarter", juce::AudioChannelSet::stereo(), true);
    for (int i = 0; i < kSlots; ++i) b = b.withOutput ("Songstarter " + juce::String (i + 1), juce::AudioChannelSet::stereo(), false); return b;
}

Processor::Processor() : juce::AudioProcessor (buses()), params (*this)
{
    renderer.onDone = [this] (int s, int semis, Rendered::Ptr r)
    {
        if (s == kSlots) { engine.audition.set (semis, r); return; }
        if (wanted[s].load() == r->key) engine.slots[s].set (semis, r);
    };
    for (int s = 0; s < kSlots; ++s) { info[s].name = "Slot " + juce::String (s + 1); engine.slots[s].onWant = [this, s] (int k) { extra[s][k >= 0].fetch_or (1 << (std::abs (k) & 31)); }; }
    startTimerHz (25);
}
Processor::~Processor() { stopTimer(); jobCancel = true; jobs.removeAllJobs (true, 30000); renderer.onDone = nullptr; }

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (auto& b : l.outputBuses) if (! b.isDisabled() && b != juce::AudioChannelSet::stereo()) return false; for (auto& b : l.inputBuses) if (! b.isDisabled() && b != juce::AudioChannelSet::stereo() && b != juce::AudioChannelSet::mono()) return false; return true;
}
void Processor::prepareToPlay (double r, int block) { rate = r; engine.prepare (r, std::max (64, block)); scratch.setSize (2 * (kSlots + 2), std::max (64, block)); ear.assign (11025 * 12, 0.0f); earCopy.assign (ear.size(), 0.0f); earPos = 0; limGain = 1; cloner.prepare (r, std::max (64, block)); madeFor = bpm.load(); lastBpm = 0; wasRunning = false; update(); }
void Processor::reset() { for (auto& s : engine.slots) s.reset(); }

void Processor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd; const int total = b.getNumSamples(); if (total == 0) return; Clock c; c.bpm = bpm.load();
    if (auto* h = getPlayHead()) if (auto p = h->getPosition()) { if (auto t = p->getBpm(); t.hasValue() && *t > 10) { c.bpm = *t; bpm = *t; } c.running = p->getIsPlaying(); c.ppq = p->getPpqPosition().orFallback (0.0); }
    keys.processNextMidiBuffer (midi, 0, total, true);
    if (isNonRealtime())                                                 // an export waits for the exact sound instead of playing a stand-in
    {
        restFor = c.bpm == lastBpm ? restFor + total : 0; const bool fresh = ! c.running || ! wasRunning || std::abs (c.ppq - nextPpq) > 0.02;
        const bool rest = fresh || restFor > 0.05 * rate; gliding = ! rest; aim (c.bpm, lastBpm, rest); lastBpm = c.bpm; update(); if (renderer.busy()) renderer.wait (60000);
    }
    else { lastBpm = 0; gliding = false; }
    if (c.running && ! wasRunning && ! isNonRealtime()) { for (auto& x : chords) x = 0; for (auto& x : engine.chroma) x = 0; chordCount = 0; forgetHeard = true; if (const int first = lastChord.exchange (-1); first >= 0) hostChord (first / 4096, first % 4096); }      // what is heard from here on decides
    hostRuns = c.running; wasRunning = c.running; nextPpq = c.ppq + total / rate * c.bpm / 60.0;
    if (auto* in = getBus (true, 0); in != nullptr && in->isEnabled()) { auto e = getBusBuffer (b, true, 0); if (e.getNumChannels() > 0) listen (e.getReadPointer (0), e.getReadPointer (e.getNumChannels() > 1 ? 1 : 0), total); }
    for (int s = 0; s < kSlots; ++s) live[s] = params.live (s);
    const int block = scratch.getNumSamples(); juce::MidiBuffer part; const float top = gainOf (params.master->load()); const bool lim = params.limiter->load() > 0.5f; const float back = std::exp (-1.0f / (float) (0.12 * rate));
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos); part.clear(); part.addEvents (midi, pos, n, -pos); float* main[2] { scratch.getWritePointer (0), scratch.getWritePointer (1) }; float* single[kSlots][2];
        for (int s = 0; s < kSlots; ++s) { auto* bus = getBus (false, s + 1); const bool on = bus != nullptr && bus->isEnabled(); for (int k = 0; k < 2; ++k) { single[s][k] = on ? scratch.getWritePointer (2 + 2 * s + k) : nullptr; if (on) std::fill (single[s][k], single[s][k] + n, 0.0f); } }
        engine.process (main, single, n, part, live, c); c.ppq += n / rate * c.bpm / 60.0;
        for (int i = 0; i < n; ++i) { float l = main[0][i] * top, r = main[1][i] * top; if (lim) { const float x = std::max (std::abs (l), std::abs (r)), need = x > 0.97f ? 0.97f / x : 1.0f; limGain = std::min (need, 1 + (limGain - 1) * back); l *= limGain; r *= limGain; } main[0][i] = l; main[1][i] = r; }
        for (int bus = 0; bus <= kSlots; ++bus) { auto* q = getBus (false, bus); if (q == nullptr || ! q->isEnabled()) continue; auto o = getBusBuffer (b, false, bus); for (int k = 0; k < std::min (2, o.getNumChannels()); ++k) o.copyFrom (k, pos, bus == 0 ? main[k] : single[bus - 1][k], n); }
    }
    auto o = getBusBuffer (b, false, 0); cloner.play (o, total); level = std::max (o.getMagnitude (0, total), level.load() * std::exp (-(float) total / (float) (0.3 * rate))); midi.clear();
}

// ---------------------------------------------------------------------------------------------------------------- key of the song
void Processor::hostChord (int root, int mask)
{
    // a host may tell a chord all along or only once, when it comes: both count
    const int id = root * 4096 + mask; const bool fresh = lastChord.exchange (id) != id; if (fresh) chordCount.fetch_add (1); const float v = fresh ? 1.0f : 0.002f; for (int i = 0; i < 12; ++i) if ((mask >> i) & 1) chords[i].store (chords[i].load() + v);
}
void Processor::listen (const float* l, const float* r, int n)
{
    if (ear.empty()) return; const double step = 11025.0 / rate; const float k = 1 - std::exp (-2 * 3.14159f * 2600.0f / (float) rate);
    for (int i = 0; i < n; ++i) { earLow += k * (0.5f * (l[i] + r[i]) - earLow); earPhase += step; if (earPhase >= 1) { earPhase -= 1; ear[(size_t) earPos] = earLow; if (++earPos >= (int) ear.size()) { earPos = (int) ear.size() / 2; if (! earReady.load()) { std::copy (ear.begin(), ear.end(), earCopy.begin()); earReady = true; } std::copy (ear.begin() + earPos, ear.end(), ear.begin()); } } }
}
// The key that was heard. It is decided while the song stands still, from what was played last; only the very first time while it runs,
// once it is clear. In an export it never changes, so that two exports are the same.
Key Processor::heardKey() const { Key k; const int v = found.load(); if (v >= 0) { k.root = v % 12; k.mode = v >= 12 ? Mode::minor : Mode::major; k.confidence = 1; } return k; }
void Processor::reconsiderKey()
{
    if (isNonRealtime()) return; if (forgetHeard.exchange (false)) { const juce::ScopedLock l (model); heardNow = {}; } float c[12], sum = 0; int by = 1; bool some = false, enough = false; Key k; for (int i = 0; i < 12; ++i) { c[i] = chords[i].load(); sum += c[i]; }
    if (chordCount.load() >= 3 && sum > 0) { k = keyFromChroma (c); some = true; enough = chordCount.load() >= 4; }
    else
    {
        { const juce::ScopedLock l (model); k = heardNow; } by = 2; some = k.known(); enough = k.confidence > 0.3f;
        if (! some) { int n = 0; for (int i = 0; i < 12; ++i) { const int v = engine.chroma[i].load(); c[i] = (float) v; n += v; } k = keyFromChroma (c); by = 3; some = n >= 9; enough = n >= 16; }
    }
    const auto now = heardKey(), was = now.known() ? now : fixedKey(); if (! k.known() || ! some) return; if (hostRuns.load() && (now.known() || ! enough)) return;
    if (by != 2 && (k.lead < 0.04f || (was.known() && semitonesBetween (was, k) != 0 && keyFit (c, k) - keyFit (c, was) < 0.06))) return;      // too close to call: stay
    foundBy = by; found = k.root + (k.mode == Mode::minor ? 12 : 0);
}
juce::String Processor::keySourceText() const { if (found.load() < 0) return T ("noch nichts gehört"); const int by = foundBy.load(); return by == 1 ? juce::String ("Akkordspur") : by == 2 ? T ("Mithören") : juce::String ("MIDI"); }
void Processor::forgetKey() { for (auto& c : chords) c = 0; for (auto& c : engine.chroma) c = 0; chordCount = 0; lastChord = -1; found = -1; const juce::ScopedLock l (model); heardNow = {}; }
Key Processor::songKey() const { if (params.keyAuto->load() > 0.5f) if (const auto k = heardKey(); k.known()) return k; return fixedKey(); }
Key Processor::fixedKey() const
{
    const int r = juce::roundToInt (params.keyRoot->load()); Key k; if (r > 0) { k.root = r - 1; k.mode = params.keyMode->load() > 0.5f ? Mode::minor : Mode::major; k.confidence = 1; return k; }
    const juce::ScopedLock l (model); if (meta.key.known()) return meta.key; for (auto& s : info) if (s.source != nullptr && ! isDrum (s.role) && s.source->info.key.known()) return s.source->info.key; return {};
}
int Processor::transposeFor (int s) const { if (info[s].source == nullptr || isDrum (info[s].role) || params.get (s, pKeyFollow) < 0.5f) return 0; return semitonesBetween (info[s].source->info.key, songKey()) + juce::roundToInt (params.transpose->load()); }

// ---------------------------------------------------------------------------------------------------------------- rendering
// The tempo the loops are made for. While it glides, not every new value is worth a new render: one serves a half percent,
// starting at its far end, and is read along with the tempo meanwhile. At rest it is exact.
void Processor::aim (double now, double before, bool exact)
{
    const double made = madeFor.load(); if (exact || before <= 0 || std::abs (now / before - 1) > 0.01) { madeFor = now; return; }
    if (std::abs (now / made - 1) > 0.0025) madeFor = now * (now > before ? 1.0023 : now < before ? 0.9977 : 1.0);
}
RenderSpec Processor::specFor (int s) const { auto q = params.spec (s); q.source = info[s].source; q.sr = rate; q.bpm = madeFor.load(); q.semitones += (float) transposeFor (s); return q; }
void Processor::publish (int s)
{
    const auto& p = info[s].pattern; if (! p.on) { engine.slots[s].set (Steps::Ptr()); return; }
    static std::mutex m; static std::vector<Steps::Ptr> kept; Steps::Ptr q = new Steps(); q->beats = p.beats; q->steps = compiled (p, params.get (s, pQuant), params.get (s, pSwing));
    { std::lock_guard<std::mutex> l (m); for (size_t i = 0; i < kept.size();) if (kept[i]->getReferenceCount() == 1) kept.erase (kept.begin() + (long) i); else ++i; kept.push_back (q); } engine.slots[s].set (q);
}
void Processor::update()
{
    const juce::ScopedLock l (model);
    for (int s = 0; s < kSlots; ++s)
    {
        engine.mute[s] = info[s].source != nullptr && (isDrum (info[s].role) || juce::roundToInt (params.get (s, pPlay)) != (int) Play::keys);
        if (info[s].source == nullptr || (gliding.load() && params.get (s, pOn) < 0.5f)) continue; auto q = specFor (s); if (info[s].pattern.on && ! info[s].source->info.isLoop) { q.quantise = q.swing = 0; } const auto k = q.key(); if (wanted[s].exchange (k) != k && info[s].pattern.on) publish (s);
        if (! engine.slots[s].has (0, k)) renderer.request (s, 0, q);
        if (info[s].pattern.on) { juce::uint64 asked = 0; for (auto& t : info[s].pattern.steps) if (const int k2 = t.semis; k2 != 0 && std::abs (k2) <= 24 && ((asked >> (k2 + 24)) & 1) == 0) { asked |= (juce::uint64) 1 << (k2 + 24); if (! engine.slots[s].has (k2, k)) renderer.request (s, k2, q); } }      // every key of the rhythm is ready before it is due
        for (int sign = 0; sign < 2; ++sign) { const int bits = extra[s][sign].exchange (0); for (int i = 1; i <= 24; ++i) if ((bits >> i) & 1) renderer.request (s, sign ? i : -i, q); }
    }
}
bool Processor::settle (int ms) { madeFor = bpm.load(); update(); return renderer.wait (ms); }

void Processor::timerCallback()
{
    if (! isNonRealtime()) { const double b = bpm.load(), before = stableBpm; if (b != stableBpm) { stableBpm = b; stableFor = 0; } else ++stableFor; if (stableFor >= 3 || ! renderer.busy()) aim (b, before, stableFor >= 3); update(); }      // what is being made while the tempo glides is finished first
    reconsiderKey(); renderer.collect();
    if (earReady.load() && jobs.getNumJobs() == 0) { juce::WeakReference<Processor> me (this); jobs.addJob ([this] { const auto k = findKey (earCopy, 11025.0); { const juce::ScopedLock l (model); if (k.confidence > 0.15f) heardNow = k; } earReady = false; }); }
}

// ---------------------------------------------------------------------------------------------------------------- slots
int Processor::freeSlot (int from) const { for (int i = from; i < kSlots; ++i) if (! info[i].used()) return i; for (int i = 0; i < from; ++i) if (! info[i].used()) return i; return -1; }
bool Processor::loadFile (int s, const juce::File& f, juce::String& e) { auto c = readAudio (f, e); if (c == nullptr) return false; setSource (s, makeSource (c, f.getFileName(), f.getFullPathName()), Library::shortName (f)); return true; }

void Processor::setSource (int s, Source::Ptr src, const juce::String& name, bool fresh)
{
    { const juce::ScopedLock l (model); info[s].source = src; info[s].name = name; info[s].role = src->info.role; if (fresh) info[s].pattern = {}; wanted[s] = 0; engine.slots[s].clear(); renderer.forget (s); }
    if (fresh)
    {
        groove[s].seed = 0; diced[s] = {}; params.resetSlot (s); const auto r = src->info.role; params.set (s, pPlay, src->info.isLoop ? 0.0f : 2.0f); if (r == Role::vocal || r == Role::guitar) params.set (s, pKeepForm, 1);
        // everything arrives at a level that leaves room for the others; the recording itself is not touched
        const float pk = db (src->info.peak), rms = db (src->info.rms); params.set (s, pLevel, std::round (2 * juce::jlimit (-24.0f, 9.0f, isDrum (r) ? -6 - pk : std::min (-7 - pk, (r == Role::bass ? -21.0f : r == Role::mix ? -19.0f : -25.0f) - rms))) / 2);
        if (r == Role::bass) { params.set (s, pDuckBy, 1); params.set (s, pDuck, 0.5f); }                 // the bass makes room for the kick from the start
    }
    if (getPlayHead() == nullptr && src->info.bpm > 0 && freeSlot() == 1) bpm = src->info.bpm;
    publish (s); update(); sendChangeMessage();
}
void Processor::setRole (int s, Role r) { const juce::ScopedLock l (model); info[s].role = r; if (info[s].source != nullptr) { auto c = info[s].source->copy(); c->info.role = r; info[s].source = c; } update(); sendChangeMessage(); }
void Processor::rename (int s, const juce::String& n) { { const juce::ScopedLock l (model); info[s].name = n; } sendChangeMessage(); }
void Processor::setPattern (int s, const Pattern& p) { { const juce::ScopedLock l (model); info[s].pattern = p; publish (s); } sendChangeMessage(); }
void Processor::clearSlot (int s) { groove[s] = {}; diced[s] = {}; { const juce::ScopedLock l (model); info[s] = {}; info[s].name = "Slot " + juce::String (s + 1); wanted[s] = 0; renderer.forget (s); engine.slots[s].clear(); } params.resetSlot (s); sendChangeMessage(); }
void Processor::clearAll() { for (int i = 0; i < kSlots; ++i) if (info[i].used()) clearSlot (i); meta = {}; sendChangeMessage(); }
void Processor::swapSlots (int a, int b)
{
    if (a == b) return; std::swap (groove[a], groove[b]); std::swap (diced[a], diced[b]); { const juce::ScopedLock l (model); std::swap (info[a], info[b]); for (int s : { a, b }) { wanted[s] = 0; renderer.forget (s); engine.slots[s].clear(); } }
    for (int p = 0; p < kSlotParams; ++p) { const float x = params.get (a, p), y = params.get (b, p); params.set (a, p, y); params.set (b, p, x); }
    for (int s = 0; s < kSlots; ++s) { const int d = juce::roundToInt (params.get (s, pDuckBy)) - 3; if (d == a) params.set (s, pDuckBy, (float) b + 3); else if (d == b) params.set (s, pDuckBy, (float) a + 3); }
    publish (a); publish (b); update(); sendChangeMessage();
}
void Processor::copySlot (int from, int to) { groove[to] = groove[from]; diced[to] = diced[from]; { const juce::ScopedLock l (model); info[to] = info[from]; wanted[to] = 0; renderer.forget (to); engine.slots[to].clear(); } for (int p = 0; p < kSlotParams; ++p) params.set (to, p, params.get (from, p)); publish (to); update(); sendChangeMessage(); }

int Processor::addLayer (int from, Lane lane, Source::Ptr sound, const juce::String& name)
{
    const int to = freeSlot (from + 1); if (to < 0 || info[from].source == nullptr || sound == nullptr) return -1; Pattern p;
    if (info[from].pattern.on) { p = info[from].pattern; const auto& h = info[from].source->info.hits; std::vector<Step> keep; for (auto& s : p.steps) { const Hit* q = s.slice < (int) h.size() ? &h[(size_t) s.slice] : nullptr; const float v = q == nullptr || lane == Lane::all ? 1.0f : lane == Lane::kick ? q->kick : lane == Lane::snare ? q->snare : q->hat; if (v < 0.4f) continue; s.slice = 0; keep.push_back (s); } p.steps = keep; } else p = layerPattern (*info[from].source, lane);
    // Two kicks can cancel each other in the bass. The layer is turned over if that makes them push in the same direction.
    if (const auto& c = info[from].source->clip; c != nullptr && lane != Lane::hat && ! p.steps.empty())
    {
        auto low = [] (const Buffer& b2, double sr2, double at, std::vector<float>& o) { o.assign (2400, 0.0f); const int s0 = (int) (at * sr2); float y1 = 0, y2 = 0; const float k = 1 - std::exp (-6.2832f * 160.0f / (float) sr2); const int m = (int) (0.05 * sr2); for (int i = 0; i < m; ++i) { float v = 0; if (s0 + i < b2.getNumSamples()) for (int ch = 0; ch < b2.getNumChannels(); ++ch) v += b2.getSample (ch, s0 + i); y1 += k * (v - y1); y2 += k * (y1 - y2); o[(size_t) (i * 48000.0 / sr2)] = y2; } };
        std::vector<float> x, y; low (sound->clip->audio, sound->clip->sr, sound->info.hits.empty() ? 0 : sound->info.hits.front().time, y); double sum = 0; const auto& h = info[from].source->info.hits; for (auto& q : h) if ((lane == Lane::kick ? q.kick : q.snare) > 0.4f) { low (c->audio, c->sr, q.time, x); for (size_t i = 0; i < x.size(); ++i) sum += x[i] * y[i]; }
        if (sum < 0) { Buffer b2 (sound->clip->audio); b2.applyGain (-1); auto t = sound->copy(); t->clip = new Clip (std::move (b2), sound->clip->sr, sound->clip->name); sound = t; }
    }
    auto c = sound->copy(); c->info.role = lane == Lane::kick ? Role::kick : lane == Lane::snare ? Role::snare : lane == Lane::hat ? Role::hat : c->info.role; c->origin = "layer"; setSource (to, c, name); setPattern (to, p); params.set (to, pQuant, params.get (from, pQuant)); params.set (to, pSwing, params.get (from, pSwing)); publish (to); return to;
}
bool Processor::splitDrums (int from)
{
    auto src = info[from].source; if (src == nullptr || src->info.hits.size() < 2) return false; const auto all = patternFromHits (*src); Pattern p[3]; for (auto& q : p) { q = all; q.steps.clear(); }
    for (auto& s : all.steps) { if (s.slice >= (int) src->info.hits.size()) continue; const auto& h = src->info.hits[(size_t) s.slice]; const int k = h.kick >= 0.4f && h.kick >= h.snare * 0.8f ? 0 : h.snare >= 0.35f ? 1 : 2; p[k].steps.push_back (s); }
    static const Role roles[3] { Role::kick, Role::snare, Role::hat }; static const char* const names[3] { "Kick", "Snare", "Hi-Hat" }; int used = 0; for (auto& q : p) used += ! q.steps.empty(); int room = 1; for (auto& i : info) room += ! i.used(); if (used < 2 || room < used) return false; bool first = true;
    for (int k = 0; k < 3; ++k) if (! p[k].steps.empty()) { const int to = first ? from : freeSlot (from + 1); first = false; auto c = src->copy(); c->info.role = roles[k]; if (to != from) { for (int q = 0; q < kSlotParams; ++q) params.set (to, q, params.get (from, q)); } setSource (to, c, T (names[k]), false); setPattern (to, p[k]); }
    return true;
}

static Source::Ptr singleStroke (Clip::Ptr c, const juce::String& kind, Role role)
{
    auto q = std::make_shared<Source>(); q->clip = c; q->origin = kind; auto& i = q->info; i.role = role; i.peak = c->audio.getMagnitude (0, c->length()); i.loopSeconds = c->seconds(); Hit h; h.strength = i.peak; h.kick = role == Role::kick; h.snare = role == Role::snare; h.hat = ! (h.kick > 0 || h.snare > 0); i.hits.push_back (h); return q;
}
Processor::Parts Processor::partsOf (const std::vector<Stem>& stems, const Source& src)
{
    Parts list; for (auto& s : stems)
    {
        // tempo, length and key belong to the whole loop; strokes and notes to the single part
        auto q = std::make_shared<Source>(); q->clip = s.clip; q->file = src.file; q->origin = "stem"; q->info = src.info; q->info.role = s.role; q->info.hits = findHits (toMono (s.clip->audio), s.clip->sr); q->info.peak = s.clip->audio.getMagnitude (0, s.clip->length()); if (isDrum (s.role)) q->info.key = {};
        if (isDrum (s.role)) for (auto& c : s.shots) q->shots.push_back (singleStroke (c, c->name, s.role)); list.push_back ({ q, s.name });
    }
    return list;
}
// the parts from slot s on, all with the gain of the whole, so that together they sound like the loop; the loop itself follows, silent
int Processor::placeParts (int s, const Parts& parts, Source::Ptr whole)
{
    std::vector<int> to; for (int k = s; k < s + kSlots && to.size() < parts.size() + 1; ++k) if (const int i = k % kSlots; i == s || ! info[i].used()) to.push_back (i); if (to.size() < parts.size() + 1) return -1;
    setSource (to.back(), whole, whole->clip->name.isNotEmpty() ? T ("Original: ") + whole->clip->name : juce::String ("Original")); const float level = params.get (to.back(), pLevel); params.set (to.back(), pDuckBy, 0); params.set (to.back(), pOn, 0);
    for (size_t i = 0; i < parts.size(); ++i) { setSource (to[i], parts[i].first, parts[i].second); params.set (to[i], pLevel, level); params.set (to[i], pDuckBy, 0); params.set (to[i], pOn, 1); if (parts[i].first->info.role != Role::vocal) params.set (to[i], pKeepForm, params.get (to.back(), pKeepForm)); } return to.back();
}

void Processor::separateIntoSlots (Source::Ptr src, std::function<void (juce::String)> done)
{
    if (src == nullptr || jobProgress.load() >= 0) return; jobCancel = false; jobProgress = 0; { const juce::ScopedLock l (textLock); jobLabel = T ("Loop wird zerlegt"); } juce::WeakReference<Processor> me (this);
    jobs.addJob ([this, me, src, done]
    {
        juce::String err; auto stems = Separator::separate (*src->clip, err, [this] (float p, const juce::String& t) { if (p >= 0) { jobProgress = juce::jlimit (0.0f, 1.0f, p); if (t.isNotEmpty()) { const juce::ScopedLock l (textLock); jobLabel = t; } } return ! jobCancel.load(); });
        auto list = std::make_shared<Parts> (partsOf (stems, *src));
        juce::MessageManager::callAsync ([me, list, err, done, src] { if (me == nullptr) return; auto& p = *me; p.jobProgress = -1; if (err.isEmpty() && ! list->empty()) { const auto key = src->info.key; p.clearAll(); p.meta.name = src->clip->name; p.meta.bpm = src->info.bpm; p.meta.key = key; p.placeParts (0, *list, src); } if (done) done (err); });
    });
}

// ---------------------------------------------------------------------------------------------------------------- results
double Processor::loopBeats() const { const juce::ScopedLock l (model); double b = 0; for (int i = 0; i < kSlots; ++i) { const auto& s = info[i]; if (! s.used() || params.get (i, pOn) < 0.5f) continue; if (s.pattern.on) b = std::max (b, s.pattern.beats); else if (s.source->info.isLoop) b = std::max (b, s.source->info.beats * std::exp2 (1.0 - params.get (i, pSpeed))); } return b > 0 ? b : 4; }
juce::MidiFile Processor::midi (int s)
{
    const auto& i = info[s]; if (i.source == nullptr) return {}; if (i.pattern.on || isDrum (i.role)) { const auto p = i.pattern.on ? i.pattern : layerPattern (*i.source, Lane::all); return midiOf (p, bpm.load(), i.role == Role::snare ? 38 : i.role == Role::hat ? 42 : 36, i.name); }
    const double k = std::exp2 (params.get (s, pSpeed) - 1.0); return midiOf (i.source->notes(), i.source->info.bpm / k, bpm.load(), transposeFor (s) + juce::roundToInt (params.get (s, pTune)), i.name);
}
static juce::File dropFile (const juce::String& name, const char* ext) { auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Songstarter").getChildFile (juce::String (ext) == "mid" ? "MIDI" : "Audio"); d.createDirectory(); return d.getNonexistentChildFile (juce::File::createLegalFileName (name), juce::String (".") + ext, false); }      // stays: the song refers to it
juce::File Processor::midiFile (int s) { const auto m = midi (s); if (m.getNumTracks() == 0) return {}; const auto f = dropFile (info[s].name, "mid"); juce::FileOutputStream o (f); return o.openedOk() && m.writeTo (o) ? f : juce::File(); }
juce::File Processor::audioFile (int s) { settle(); const double b = info[s].pattern.on ? info[s].pattern.beats : info[s].source->info.isLoop ? info[s].source->info.beats * std::exp2 (1.0 - params.get (s, pSpeed)) : 0; const auto a = bounce (s, b); const auto f = dropFile (info[s].name + " " + juce::String (bpm.load(), 0) + " BPM", "wav"); return writeWav (f, a, rate) ? f : juce::File(); }
juce::File Processor::mixFile() { settle(); const auto a = bounce (-1, loopBeats()); const auto f = dropFile ((meta.name.isEmpty() ? juce::String ("Songstarter") : meta.name) + " " + juce::String (bpm.load(), 0) + " BPM", "wav"); return writeWav (f, a, rate) ? f : juce::File(); }

Buffer Processor::bounce (int only, double beats, bool)
{
    auto e = std::make_unique<Engine>(); constexpr int bs = 512; e->prepare (rate, bs); LiveParams v[kSlots]; const double b = bpm.load(); const bool single = beats <= 0; int len = (int) std::lround (beats * 60.0 / b * rate); if (single) { auto r = engine.slots[only].current(); len = r != nullptr ? r->audio.getNumSamples() : 1; beats = 4; }
    { const juce::ScopedLock l (model); for (int s = 0; s < kSlots; ++s) { v[s] = params.live (s); v[s].solo = only < 0 && v[s].solo; if (only >= 0 && s != only) { if (info[s].used() && params.get (s, pOn) > 0.5f) { v[s].level = -100; } } auto r = engine.slots[s].current(); if (r != nullptr) e->slots[s].set (0, r); if (only == s) { v[s].on = true; } if (info[s].pattern.on) { Steps::Ptr q = new Steps(); q->beats = info[s].pattern.beats; q->steps = compiled (info[s].pattern, params.get (s, pQuant), params.get (s, pSwing)); e->slots[s].set (q); } } }
    // one round ahead, so echoes and hall of the end are already there at the beginning
    Buffer out (2, len), w (2, bs); const int lead = single ? 0 : len; juce::MidiBuffer m; if (single) m.addEvent (juce::MidiMessage::noteOn (only + 1, 60, 1.0f), 0); double at = 0;
    for (int pos = -lead; pos < len;) { const int n = pos < 0 ? std::min (bs, -pos) : std::min (bs, len - pos); Clock c; c.bpm = b; c.running = ! single; c.ppq = (pos < 0 ? (double) (pos + lead) : (double) pos) / rate * b / 60.0; juce::ignoreUnused (at); float* o[2] { w.getWritePointer (0), w.getWritePointer (1) }; e->process (o, nullptr, n, m, v, c); m.clear(); if (pos >= 0) for (int k = 0; k < 2; ++k) out.copyFrom (k, pos, w, k, 0, n); pos += n; }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------- listening
void Processor::audition (Source::Ptr s)
{
    if (s == nullptr) return; RenderSpec q; q.source = s; q.sr = rate; q.bpm = s->info.isLoop ? bpm.load() : 120; if (! isDrum (s->info.role)) q.semitones = (float) (semitonesBetween (s->info.key, songKey()) + juce::roundToInt (params.transpose->load())); engine.audition.clear(); renderer.forget (kSlots); renderer.request (kSlots, 0, q); engine.auditionStart = 1; auditionOn = true;
}
void Processor::audition (const juce::File& f) { const auto id = ++auditionId; auditionFile = f; auditionOn = true; engine.auditionStart = -1; juce::WeakReference<Processor> me (this); juce::Thread::launch ([me, f, id] { juce::String e; auto c = readAudio (f, e); if (c == nullptr) return; auto s = makeSource (c, f.getFileName(), f.getFullPathName()); juce::MessageManager::callAsync ([me, s, id] { if (me != nullptr && me->auditionId == id) me->audition (s); }); }); }
void Processor::stopAudition() { ++auditionId; auditionOn = false; engine.auditionStart = -1; }

// ---------------------------------------------------------------------------------------------------------------- CELL
EchoformProcessor& Processor::cell() { if (cellEngine == nullptr) { cellEngine = std::make_unique<EchoformProcessor>(); cellEngine->setPlayConfigDetails (0, 2, 48000, 512); cellEngine->prepareToPlay (48000, 512); } return *cellEngine; }
Source::Ptr Processor::cellSound (const ef::PresetInfo& p) { auto s = cell().renderPreset (p); if (s == nullptr) return nullptr; Clip::Ptr c = new Clip (Buffer (s->audio), s->sampleRate, p.name); auto r = makeSource (c, p.name + " one_shot"); r->origin = "cell"; cloner.attach (*r, p); r->info.role = p.category == "Kick" ? Role::kick : p.category == "Snare" || p.category == "Clap" ? Role::snare : p.category == "Hi-Hat" ? Role::hat : p.category == "Percussion" || p.category == "Becken" ? Role::percussion : p.category == "808" || p.category == "Bass" || p.category == "Reese" ? Role::bass : Role::lead; if (! isDrum (r->info.role)) { r->info.key.root = p.note % 12; r->info.key.mode = Mode::minor; } return r; }

// ---------------------------------------------------------------------------------------------------------------- saving
juce::var PresetMeta::toVar() const { auto* o = new juce::DynamicObject(); o->setProperty ("name", name); o->setProperty ("section", section); o->setProperty ("category", category); o->setProperty ("sub", sub); o->setProperty ("genre", genre); o->setProperty ("bpm", bpm); o->setProperty ("keyRoot", key.root); o->setProperty ("keyMinor", key.mode == Mode::minor); o->setProperty ("slots", slots); o->setProperty ("tags", tags.joinIntoString ("|")); return o; }
PresetMeta PresetMeta::fromVar (const juce::var& v) { PresetMeta m; m.name = v["name"].toString(); m.section = v["section"].toString(); m.category = v["category"].toString(); m.sub = v["sub"].toString(); m.genre = v["genre"].toString(); m.bpm = v["bpm"]; m.key.root = v.hasProperty ("keyRoot") ? (int) v["keyRoot"] : -1; m.key.mode = (bool) v["keyMinor"] ? Mode::minor : Mode::major; m.key.confidence = 1; m.slots = v["slots"]; m.tags.addTokens (v["tags"].toString(), "|", ""); m.tags.removeEmptyStrings(); return m; }

// layout of the file: "SGST", version, length and text of the head, length and text of the body, then the recordings as FLAC
static constexpr int kMagic = 0x54534753;
static juce::MemoryBlock pack (const Clip& c, double& scale)
{
    Buffer b (c.audio); const float pk = b.getMagnitude (0, b.getNumSamples()); scale = pk > 0.999f ? pk / 0.999 : 1.0; if (scale > 1) b.applyGain ((float) (1 / scale)); juce::MemoryBlock m; juce::FlacAudioFormat f; auto o = std::make_unique<juce::MemoryOutputStream> (m, false); std::unique_ptr<juce::AudioFormatWriter> w (f.createWriterFor (o.get(), c.sr, (unsigned) b.getNumChannels(), 24, {}, 4)); if (w == nullptr) return {}; o.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); w.reset(); return m;
}
void Processor::writeState (juce::OutputStream& out, const PresetMeta& head, int only)
{
    const juce::ScopedLock l (model); juce::Array<juce::var> slots; std::vector<const juce::MemoryBlock*> blobs; std::vector<juce::uint64> ids; std::vector<Packed> keep; auto round = [] (double v, double k) { return std::round (v * k) / k; };
    std::map<juce::uint64, double> scales;
    for (int s = 0; s < kSlots; ++s)
    {
        const auto& i = info[s]; if (! i.used() || (only >= 0 && s != only)) continue; auto* o = new juce::DynamicObject(); juce::var v (o); o->setProperty ("slot", s); o->setProperty ("name", i.name); o->setProperty ("role", roleId (i.role)); o->setProperty ("file", i.source->file); o->setProperty ("origin", i.source->origin); if (const auto& b = i.source->patch; ! b.isEmpty()) { juce::MemoryOutputStream z; { juce::GZIPCompressorOutputStream gz (z, 6); gz.write (b.getData(), b.getSize()); } o->setProperty ("patch", juce::Base64::toBase64 (z.getData(), z.getDataSize())); o->setProperty ("patchNote", i.source->patchNote); o->setProperty ("patchHold", i.source->patchHold); o->setProperty ("patchGain", i.source->patchGain); }
        const auto& a = i.source->info; o->setProperty ("bpm", a.bpm); o->setProperty ("beats", a.beats); o->setProperty ("seconds", a.loopSeconds); o->setProperty ("loop", a.isLoop); o->setProperty ("keyRoot", a.key.root); o->setProperty ("keyMinor", a.key.mode == Mode::minor); o->setProperty ("cents", a.cents);
        juce::Array<juce::var> h; for (auto& q : a.hits) { h.add (round (q.time, 1e11)); for (double x : { q.strength, q.kick, q.snare, q.hat }) h.add (round (x, 1e7)); } o->setProperty ("hits", h);
        if (i.source->hasNotes()) { juce::Array<juce::var> n; for (auto& q : i.source->notes()) { n.add (round (q.start, 1e11)); n.add (round (q.end, 1e11)); n.add (q.pitch); n.add (round (q.velocity, 1e7)); } o->setProperty ("notes", n); }
        o->setProperty ("grooveDensity", round (groove[s].density, 1e7)); o->setProperty ("grooveLanes", groove[s].lanes); if (groove[s].seed != 0 && i.pattern == diced[s]) o->setProperty ("grooveSeed", juce::String (groove[s].seed));
        if (! i.pattern.steps.empty()) { juce::Array<juce::var> n; for (auto& q : i.pattern.steps) for (double x : { round (q.beat, 1e11), round (q.velocity, 1e7), (double) q.slice, round (q.length, 1e7), (double) q.semis, (double) q.repeats, round (q.chance, 1e7) }) n.add (x); o->setProperty ("steps", n); { juce::Array<juce::var> t; for (size_t q = 0; q < i.pattern.steps.size(); ++q) if (i.pattern.steps[q].over) t.add ((int) q); if (! t.isEmpty()) o->setProperty ("stepsOver", t); } o->setProperty ("stepsOn", i.pattern.on); o->setProperty ("stepBeats", i.pattern.beats); }
        auto* p = new juce::DynamicObject(); for (int k = 0; k < kSlotParams; ++k) if (const float x = params.get (s, k); std::abs (x - def (k).def) > 1e-6f) p->setProperty (def (k).id, x); o->setProperty ("params", juce::var (p));
        // slots that share a recording store it once; what was packed before is taken from the store
        auto store = [&] (const Clip::Ptr& clip)
        {
            const auto cid = (juce::uint64) (juce::pointer_sized_int) clip.get(); for (size_t k = 0; k < ids.size(); ++k) if (ids[k] == cid) return (int) k; Packed q; q.id = cid; bool have = false; for (auto& c : packed) if (c.id == cid) { q = c; have = true; } const float pk = clip->audio.getMagnitude (0, clip->length()); double sc = pk > 0.999f ? pk / 0.999 : 1.0; if (! have) q.flac = pack (*clip, sc); scales[cid] = sc; keep.push_back (std::move (q)); ids.push_back (cid); return (int) ids.size() - 1;
        };
        const int at = store (i.source->clip); o->setProperty ("audio", at); o->setProperty ("gain", scales[ids[(size_t) at]]); if (! i.source->tuned.empty()) { juce::Array<juce::var> t; for (auto& q : i.source->tuned) { const int k = store (q.second->clip); t.add (q.first); t.add (k); t.add (scales[ids[(size_t) k]]); } o->setProperty ("tuned", t); }
        if (! i.source->shots.empty()) { juce::Array<juce::var> t; for (auto& q : i.source->shots) { const int k = store (q->clip); t.add (k); t.add (scales[ids[(size_t) k]]); t.add (q->origin); } o->setProperty ("shots", t); } slots.add (v);
    }
    if (only < 0) packed = keep; auto* body = new juce::DynamicObject(); juce::var bv (body); body->setProperty ("slots", slots); body->setProperty ("audio", (int) keep.size()); auto* g = new juce::DynamicObject(); for (auto* id : { "master", "keyroot", "keymode", "keyauto", "transpose", "limiter" }) g->setProperty (id, params.state.getRawParameterValue (id)->load()); body->setProperty ("song", juce::var (g)); if (only < 0) { body->setProperty ("heardKey", found.load()); body->setProperty ("heardBy", foundBy.load()); } body->setProperty ("width", uiWidth.load()); body->setProperty ("crt", tube.load());
    auto m = head; m.slots = slots.size(); const auto a = juce::JSON::toString (m.toVar(), true), b = juce::JSON::toString (bv, true); out.writeInt (kMagic); out.writeInt (1); out.writeInt ((int) a.getNumBytesAsUTF8()); out.write (a.toRawUTF8(), a.getNumBytesAsUTF8()); out.writeInt ((int) b.getNumBytesAsUTF8()); out.write (b.toRawUTF8(), b.getNumBytesAsUTF8());
    for (auto& q : keep) { out.writeInt ((int) q.flac.getSize()); out.write (q.flac.getData(), q.flac.getSize()); }
}
static juce::String readText (juce::InputStream& in, int most) { const int n = in.readInt(); if (n < 0 || n > most) return {}; juce::MemoryBlock m; in.readIntoMemoryBlock (m, n); return juce::String::fromUTF8 ((const char*) m.getData(), (int) m.getSize()); }
bool Processor::readState (juce::InputStream& in, juce::String& e, int into)
{
    if (in.readInt() != kMagic || in.readInt() != 1) { e = T ("Das ist kein Songstarter-Preset."); return false; } const auto head = juce::JSON::parse (readText (in, 1 << 20)), body = juce::JSON::parse (readText (in, 1 << 26)); if (! body.isObject()) { e = T ("Das Preset ist beschädigt."); return false; }
    std::vector<Clip::Ptr> clips; juce::FlacAudioFormat f; for (int i = 0; i < (int) body["audio"]; ++i) { const int n = in.readInt(); if (n <= 0 || n > (1 << 29)) { e = T ("Das Preset ist beschädigt."); return false; } juce::MemoryBlock m; in.readIntoMemoryBlock (m, n); std::unique_ptr<juce::AudioFormatReader> r (f.createReaderFor (new juce::MemoryInputStream (m, true), true)); if (r == nullptr) { e = T ("Eine Aufnahme im Preset ist beschädigt."); return false; } Buffer b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); clips.push_back (new Clip (std::move (b), r->sampleRate)); }
    if (into < 0) for (int s = 0; s < kSlots; ++s) { { const juce::ScopedLock l (model); info[s] = {}; info[s].name = "Slot " + juce::String (s + 1); wanted[s] = 0; renderer.forget (s); engine.slots[s].clear(); } }
    std::vector<bool> scaled (clips.size(), false); auto* list = body["slots"].getArray(); bool seen[kSlots] {};
    if (list != nullptr) for (auto& v : *list)
    {
        int s = v["slot"]; const int a = v["audio"]; if (into >= 0) { if (seen[into]) break; s = into; } if (s < 0 || s >= kSlots || a < 0 || a >= (int) clips.size()) continue; seen[s] = true; if (! scaled[(size_t) a]) { scaled[(size_t) a] = true; if (const double g = v["gain"]; g > 1) clips[(size_t) a]->audio.applyGain ((float) g); clips[(size_t) a]->name = v["name"].toString(); }
        auto src = std::make_shared<Source>(); src->clip = clips[(size_t) a]; src->file = v["file"].toString(); src->origin = v["origin"].toString(); if (const auto t = v["patch"].toString(); t.isNotEmpty()) { juce::MemoryOutputStream z; if (juce::Base64::convertFromBase64 (z, t)) { juce::MemoryInputStream zi (z.getData(), z.getDataSize(), false); juce::GZIPDecompressorInputStream gz (zi); gz.readIntoMemoryBlock (src->patch, 1 << 28); } src->patchNote = v["patchNote"]; src->patchHold = v["patchHold"]; src->patchGain = (float) (double) v["patchGain"]; } auto& i = src->info; i.bpm = v["bpm"]; i.beats = v["beats"]; i.loopSeconds = v["seconds"]; i.isLoop = v["loop"]; i.key.root = v["keyRoot"]; i.key.mode = (bool) v["keyMinor"] ? Mode::minor : Mode::major; i.key.confidence = 1; i.cents = (float) (double) v["cents"]; i.role = roleFromId (v["role"].toString());
        if (auto* h = v["hits"].getArray()) for (int k = 0; k + 4 < h->size(); k += 5) { Hit q; q.time = (*h)[k]; q.strength = (float) (*h)[k + 1]; q.kick = (float) (*h)[k + 2]; q.snare = (float) (*h)[k + 3]; q.hat = (float) (*h)[k + 4]; i.hits.push_back (q); }
        if (auto* h = v["notes"].getArray()) { std::vector<Note> n; for (int k = 0; k + 3 < h->size(); k += 4) { Note q; q.start = (*h)[k]; q.end = (*h)[k + 1]; q.pitch = (*h)[k + 2]; q.velocity = (float) (*h)[k + 3]; n.push_back (q); } src->setNotes (std::move (n)); }
        if (auto* h = v["tuned"].getArray()) for (int k = 0; k + 2 < h->size(); k += 3) { const int c = (*h)[k + 1]; if (c < 0 || c >= (int) clips.size()) continue; if (! scaled[(size_t) c]) { scaled[(size_t) c] = true; if (const double g = (*h)[k + 2]; g > 1) clips[(size_t) c]->audio.applyGain ((float) g); } auto t = std::make_shared<Source>(); t->clip = clips[(size_t) c]; t->info = src->info; t->origin = src->origin; src->tuned[(int) (*h)[k]] = t; }
        if (auto* h = v["shots"].getArray()) for (int k = 0; k + 2 < h->size(); k += 3) { const int c = (*h)[k]; if (c < 0 || c >= (int) clips.size()) continue; if (! scaled[(size_t) c]) { scaled[(size_t) c] = true; if (const double g = (*h)[k + 1]; g > 1) clips[(size_t) c]->audio.applyGain ((float) g); } src->shots.push_back (singleStroke (clips[(size_t) c], (*h)[k + 2].toString(), i.role)); }
        Pattern p; if (auto* h = v["steps"].getArray()) { p.on = v["stepsOn"]; p.beats = juce::jlimit (1.0, 256.0, (double) v["stepBeats"]); for (int k = 0; k + 6 < h->size(); k += 7) { Step q; q.beat = (*h)[k]; q.velocity = (float) (*h)[k + 1]; q.slice = (*h)[k + 2]; q.length = (float) (*h)[k + 3]; q.semis = (*h)[k + 4]; q.repeats = (*h)[k + 5]; q.chance = (float) (*h)[k + 6]; p.steps.push_back (q); } if (auto* t = v["stepsOver"].getArray()) for (auto& q : *t) if (const int at = q; at >= 0 && at < (int) p.steps.size()) p.steps[(size_t) at].over = true; }
        groove[s] = {}; if (v.hasProperty ("grooveDensity")) { groove[s].density = juce::jlimit (0.0f, 1.0f, (float) v["grooveDensity"]); groove[s].lanes = (int) v["grooveLanes"] & 7; groove[s].seed = v["grooveSeed"].toString().getLargeIntValue(); } diced[s] = p;
        { const juce::ScopedLock l (model); info[s].source = src; info[s].name = v["name"].toString(); info[s].role = i.role; info[s].pattern = p; if (into >= 0) { wanted[s] = 0; renderer.forget (s); engine.slots[s].clear(); } }
        for (int k = 0; k < kSlotParams; ++k) { const auto& x = v["params"][def (k).id]; params.set (s, k, x.isVoid() ? def (k).def : (float) x); } publish (s);
    }
    if (into >= 0) { if (params.get (into, pDuckBy) >= 3) params.set (into, pDuckBy, 1); update(); sendChangeMessage(); return true; }
    for (int s = 0; s < kSlots; ++s) if (! seen[s]) params.resetSlot (s);
    meta = PresetMeta::fromVar (head); if (getPlayHead() == nullptr && meta.bpm > 0) bpm = meta.bpm; madeFor = bpm.load(); if (const int w = body["width"]; w > 300) uiWidth = w; if (body.hasProperty ("crt")) tube = (bool) body["crt"];
    found = body.hasProperty ("heardKey") ? juce::jlimit (-1, 23, (int) body["heardKey"]) : -1; foundBy = (int) body["heardBy"];
    if (auto* g = body["song"].getDynamicObject()) for (auto& q : g->getProperties()) if (auto* p = params.state.getParameter (q.name.toString())) p->setValueNotifyingHost (p->convertTo0to1 ((float) q.value));
    update(); sendChangeMessage(); return true;
}
bool Processor::saveSlot (int s, const juce::File& f, PresetMeta m)
{
    if (! info[s].used()) return false; m.section = "instrument"; if (m.bpm <= 0) m.bpm = info[s].source->info.bpm; m.key = info[s].source->info.key; f.getParentDirectory().createDirectory(); juce::TemporaryFile t (f); { juce::FileOutputStream o (t.getFile()); if (! o.openedOk()) return false; writeState (o, m, s); o.flush(); if (o.getStatus().failed()) return false; } return t.overwriteTargetFileWithTemporary();
}
bool Processor::loadSlot (int s, const juce::File& f, juce::String& e) { juce::FileInputStream i (f); if (! i.openedOk()) { e = T ("Das Preset fehlt: ") + f.getFileName(); return false; } juce::BufferedInputStream b (i, 1 << 16); return readState (b, e, s); }
std::shared_ptr<Processor::Snapshot> Processor::snapshot() const { auto q = std::make_shared<Snapshot>(); const juce::ScopedLock l (model); for (int s = 0; s < kSlots; ++s) { q->info[s] = info[s]; q->groove[s] = groove[s]; q->diced[s] = diced[s]; for (int k = 0; k < kSlotParams; ++k) q->values[s][k] = params.get (s, k); } q->meta = meta; return q; }
void Processor::restore (const Snapshot& q)
{
    for (int s = 0; s < kSlots; ++s)
    {
        const bool other = info[s].source != q.info[s].source; { const juce::ScopedLock l (model); info[s] = q.info[s]; groove[s] = q.groove[s]; diced[s] = q.diced[s]; if (other) { wanted[s] = 0; renderer.forget (s); engine.slots[s].clear(); } }
        for (int k = 0; k < kSlotParams; ++k) if (params.get (s, k) != q.values[s][k]) params.set (s, k, q.values[s][k]); publish (s);
    }
    meta = q.meta; update(); sendChangeMessage();
}
void Processor::loadLater (int s, const juce::File& f, std::function<void (juce::String)> done, bool replaceAll)
{
    ++pending[s]; juce::WeakReference<Processor> me (this); sendChangeMessage();
    juce::Thread::launch ([me, s, f, done, replaceAll]
    {
        juce::String e; auto c = readAudio (f, e); auto src = c != nullptr ? makeSource (c, f.getFileName(), f.getFullPathName()) : Source::Ptr(); auto parts = std::make_shared<Parts>(); if (src != nullptr && src->info.isLoop) if (const auto d = Separator::prepared (f); d != juce::File()) *parts = partsOf (Separator::load (d), *src);
        juce::MessageManager::callAsync ([me, s, f, e, src, done, parts, replaceAll] { if (me == nullptr) return; --me->pending[s]; auto err = e; if (src != nullptr && replaceAll) { me->clearAll(); me->meta.name = Library::shortName (f); me->meta.bpm = src->info.bpm; me->meta.key = src->info.key; } if (src == nullptr) me->sendChangeMessage(); else if (parts->empty()) me->setSource (s, src, Library::shortName (f)); else if (me->placeParts (s, *parts, src) < 0) { me->setSource (s, src, Library::shortName (f)); err = T ("Für die ") + juce::String ((int) parts->size()) + T (" Elemente dieses Loops fehlen freie Plätze, er liegt als Ganzes hier."); } if (done) done (err); });
    });
}
void Processor::findNotes (int s)
{
    auto src = info[s].source; if (src == nullptr || src->hasNotes() || isDrum (src->info.role)) return; juce::WeakReference<Processor> me (this);
    juce::Thread::launch ([me, src] { src->notes(); juce::MessageManager::callAsync ([me] { if (me != nullptr) me->sendChangeMessage(); }); });
}
void Processor::getStateInformation (juce::MemoryBlock& m) { juce::MemoryOutputStream o (m, false); writeState (o, meta); }
void Processor::setStateInformation (const void* d, int n) { juce::MemoryInputStream i (d, (size_t) n, false); juce::String e; readState (i, e); }
juce::File Processor::presetFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Songstarter").getChildFile ("Presets"); }
bool Processor::savePreset (const juce::File& f, PresetMeta m) { if (m.bpm <= 0) m.bpm = bpm.load(); if (! m.key.known()) m.key = songKey(); f.getParentDirectory().createDirectory(); const auto t = f.getSiblingFile (f.getFileName() + ".part"); { juce::FileOutputStream o (t); if (! o.openedOk()) return false; o.setPosition (0); o.truncate(); writeState (o, m); o.flush(); if (o.getStatus().failed()) return false; } if (! t.moveFileTo (f)) return false; meta = m; meta.file = f; sendChangeMessage(); return true; }
bool Processor::loadPreset (const juce::File& f, juce::String& e)
{
    juce::FileInputStream i (f); if (! i.openedOk()) { e = T ("Das Preset fehlt: ") + f.getFileName(); return false; }
    const float keep[] { params.keyRoot->load(), params.keyMode->load(), params.keyAuto->load(), params.master->load() }; const int heardWas = found.load(), byWas = foundBy.load(); juce::BufferedInputStream b (i, 1 << 16); if (! readState (b, e)) return false; meta.file = f;      // tempo, key and volume belong to the song, not to the preset
    int k = 0; for (auto* id : { "keyroot", "keymode", "keyauto", "master" }) { auto* p = params.state.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (keep[k++])); } found = heardWas; foundBy = byWas; update(); return true;
}
bool Processor::readMeta (const juce::File& f, PresetMeta& m) { juce::FileInputStream i (f); if (! i.openedOk() || i.readInt() != kMagic || i.readInt() != 1) return false; const auto v = juce::JSON::parse (readText (i, 1 << 20)); if (! v.isObject()) return false; m = PresetMeta::fromVar (v); m.file = f; return true; }

juce::AudioProcessorEditor* Processor::createEditor()
{
   #ifdef SONGSTARTER_NO_EDITOR
    return nullptr;
   #else
    return makeEditor (*this);
   #endif
}
} // namespace st

#ifndef SONGSTARTER_NO_ENTRY
// called by the VST3 wrapper (see cmake/PatchJuce.cmake): bit 0 of the mask is a semitone above the root, the root itself is always there
static void chordOfHost (juce::AudioProcessor& p, int root, int mask) { if (auto* s = dynamic_cast<st::Processor*> (&p)) { int all = 1 << (root % 12); for (int i = 0; i < 11; ++i) if ((mask >> i) & 1) all |= 1 << ((root + 1 + i) % 12); s->hostChord (root % 12, all); } }
void (*songstarterHostChord) (juce::AudioProcessor&, int, int) = chordOfHost;
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new st::Processor(); }
#endif
