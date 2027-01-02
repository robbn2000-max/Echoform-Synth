#include "Model.h"

namespace st
{
Transcriber::Options Source::options() const
{
    Transcriber::Options o; o.loop = info.isLoop; if (info.role == Role::bass) { o.mono = true; o.lowest = 21; o.highest = 72; } else if (info.role == Role::vocal || info.role == Role::lead) o.mono = false; return o;
}
// The net hears low notes late and lets go of them early. The strokes of the recording say where they really begin, its level where they end.
static void settleNotes (std::vector<Note>& v, const Buffer& b, double sr, const std::vector<Hit>& hits)
{
    const int hop = (int) (0.01 * sr), n = b.getNumSamples() / std::max (1, hop); if (n < 4) return; std::vector<float> lev ((size_t) n); for (int i = 0; i < n; ++i) { float s = 0; for (int c = 0; c < b.getNumChannels(); ++c) s = std::max (s, b.getRMSLevel (c, i * hop, hop)); lev[(size_t) i] = s; }
    std::sort (v.begin(), v.end(), [] (auto& x, auto& y) { return x.start < y.start; }); auto at = [&] (double t) { return juce::jlimit (0, n - 1, (int) (t * sr / hop)); };
    for (size_t i = 0; i < v.size(); ++i) { auto& q = v[i]; const double floor = i > 0 ? v[i - 1].start + 0.03 : -1; double best = -1; float how = 0; for (auto& h : hits) if (h.time > floor && h.time > q.start - 0.19 && h.time < q.start + 0.05) { const float w = (0.2f + h.strength) * (1 - 2.0f * (float) std::abs (h.time - q.start)); if (w > how) { how = w; best = h.time; } } if (best >= 0) q.start = best; }
    for (size_t i = 0; i < v.size(); ++i) { auto& q = v[i]; const double stop = i + 1 < v.size() ? v[i + 1].start : n * hop / sr; if (q.end >= stop) { if (i + 1 < v.size()) q.end = std::max (q.start + 0.02, stop); continue; } float top = 0; for (int k = at (q.start); k <= at (q.end); ++k) top = std::max (top, lev[(size_t) k]); int k = at (q.end); while (k + 1 < n && (k + 1) * hop / sr < stop && lev[(size_t) k + 1] > top * 0.1f && lev[(size_t) k + 1] < lev[(size_t) k] * 1.4f) ++k; q.end = std::min (stop, std::max (q.end, (k + 1) * hop / sr)); }
}
const std::vector<Note>& Source::notes (const std::function<bool (float)>& progress)
{
    std::lock_guard<std::mutex> l (lock); if (! ready.load()) { if (clip != nullptr && ! isDrum (info.role)) { Buffer part (clip->audio.getNumChannels(), std::min (clip->length(), std::max (1024, (int) std::lround (info.loopSeconds * clip->sr)))); for (int c = 0; c < part.getNumChannels(); ++c) part.copyFrom (c, 0, clip->audio, c, 0, std::min (part.getNumSamples(), clip->length())); bool given = false; auto n = Transcriber::transcribe (part, clip->sr, options(), [&] (float p) { if (progress && ! progress (p)) given = true; return ! given; }); if (given) return found; if (options().mono) settleNotes (n, part, clip->sr, info.hits); found = std::move (n); } ready = true; }
    return found;
}
Source::Ptr Source::copy() const { auto s = std::make_shared<Source>(); s->clip = clip; s->info = info; s->file = file; s->origin = origin; s->patch = patch; s->patchNote = patchNote; s->patchHold = patchHold; s->patchGain = patchGain; s->tuned = tuned; s->shots = shots; std::lock_guard<std::mutex> l (lock); s->found = found; s->ready = ready.load(); return s; }

Source::Ptr makeSource (Clip::Ptr c, const juce::String& name, const juce::String& file) { auto s = std::make_shared<Source>(); s->clip = c; s->file = file; s->info = analyse (c->audio, c->sr, name); s->origin = s->info.isLoop ? "loop" : "shot"; return s; }

static int sliceOf (const Source& s, size_t hit) { juce::ignoreUnused (s); return (int) hit; }
Pattern patternFromHits (const Source& s, double speed)
{
    Pattern p; p.on = true; p.beats = std::max (1.0, s.info.beats * speed); const double k = s.info.bpm / 60.0 * speed;
    for (size_t i = 0; i < s.info.hits.size(); ++i) { Step q; q.beat = s.info.hits[i].time * k; if (q.beat >= p.beats) break; q.slice = sliceOf (s, i); q.velocity = 0.8f; p.steps.push_back (q); }      // the slices carry their own loudness
    return p;
}
Pattern layerPattern (const Source& s, Lane lane)
{
    Pattern p; p.on = true; p.beats = std::max (1.0, s.info.beats); const double k = s.info.bpm / 60.0;
    for (auto& h : s.info.hits) { const float v = lane == Lane::kick ? h.kick : lane == Lane::snare ? h.snare : lane == Lane::hat ? h.hat : h.strength; if (v < 0.4f || h.time * k >= p.beats) continue; Step q; q.beat = h.time * k; q.velocity = juce::jlimit (0.2f, 1.0f, 0.25f + 0.75f * v); p.steps.push_back (q); }
    return p;
}
std::vector<Step> compiled (const Pattern& p, float quantise, float swing)
{
    std::vector<Step> out; juce::Random dice (17);
    for (auto s : p.steps)
    {
        if (s.beat < 0 || s.beat >= p.beats) continue; if (s.chance < 1 && dice.nextFloat() > s.chance) continue;
        const long k = std::lround (s.beat * 4); s.beat += (k * 0.25 - s.beat) * quantise; if ((k & 1) != 0) s.beat += swing * 0.125; if (s.beat >= p.beats) s.beat -= p.beats; s.beat = std::max (0.0, s.beat);
        const int r = juce::jlimit (1, 8, s.repeats); const double each = 0.25 * (r > 4 ? 2 : 1) / r; for (int i = 0; i < r; ++i) { auto q = s; q.beat = s.beat + i * each; if (q.beat >= p.beats) break; q.repeats = 1; if (i > 0) q.velocity *= 0.82f + 0.03f * (float) i; if (r > 1) q.length = (float) each; out.push_back (q); }
    }
    std::sort (out.begin(), out.end(), [] (const Step& a, const Step& b) { return a.beat < b.beat; }); return out;
}

static juce::MidiFile file (const std::vector<Note>& beats, double bpm, const juce::String& name)
{
    juce::MidiMessageSequence t; t.addEvent (juce::MidiMessage::textMetaEvent (3, name)); t.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::lround (60.0e6 / bpm))); t.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4)); double end = 0;
    for (auto& n : beats) { const double a = std::round (n.start * 960), b = std::max (a + 20, std::round (n.end * 960) - 1); t.addEvent (juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, n.pitch), juce::jlimit (0.01f, 1.0f, n.velocity)), a); t.addEvent (juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, n.pitch)), b); end = std::max (end, b); }
    t.sort(); t.updateMatchedPairs(); t.addEvent (juce::MidiMessage::endOfTrack(), end + 1); juce::MidiFile f; f.setTicksPerQuarterNote (960); f.addTrack (t); return f;
}
juce::MidiFile midiOf (const std::vector<Note>& s, double rec, double song, int transpose, const juce::String& name) { auto v = s; const double k = (rec > 0 ? rec : song) / 60.0; for (auto& n : v) { n.start *= k; n.end *= k; n.pitch += transpose; } return file (v, song, name); }
juce::MidiFile midiOf (const Pattern& p, double song, int key, const juce::String& name) { std::vector<Note> v; for (auto& s : compiled (p, 0, 0)) { Note n; n.start = s.beat; n.end = s.beat + (s.length > 0 ? s.length : 0.2); n.pitch = key + s.semis; n.velocity = s.velocity; v.push_back (n); } return file (v, song, name); }
} // namespace st
