#include "Rhythm.h"

namespace st
{
enum { kickMove, kickMore, kickLess, kickSync, snareGhost, snareHalf, hatSixteen, hatEight, hatOff, hatRolls, hatTriplet, fillEnd, reshuffle };
const std::vector<RhythmStyle>& rhythmStyles()
{
    static const std::vector<RhythmStyle> s { { "Kick: versetzt", 0 }, { "Kick: dichter", 0 }, { "Kick: sparsamer", 0 }, { "Kick: Synkopen", 0 }, { "Snare: Ghost Notes", 1 }, { "Snare: Half-Time", 1 }, { "Hi-Hat: Sechzehntel", 2 }, { "Hi-Hat: Achtel", 2 }, { "Hi-Hat: Offbeat", 2 }, { "Hi-Hat: Rolls", 2 }, { "Hi-Hat: Triolen", 2 }, { "Fill am Ende", 3 }, { "Schläge neu gemischt", 3 } }; return s;
}

namespace
{
struct Maker
{
    struct Ev { Step s; int lane = 2; bool fresh = false; };
    const Source& src; juce::Random& r; double beats = 4, k = 1; int only = -1, grid = 16, bars = 1; std::vector<int> lane; std::vector<double> avail; std::vector<Ev> ev; double lean[16] {}; int last[3] { -1, -1, -1 }; std::vector<float> airs;

    Maker (const Source& q, Role role, juce::Random& d) : src (q), r (d)
    {
        const auto& h = q.info.hits; beats = std::max (1.0, q.info.beats); k = q.info.bpm / 60; only = role == Role::kick ? 0 : role == Role::snare ? 1 : role == Role::hat || role == Role::percussion ? 2 : -1; grid = std::max (4, (int) std::lround (beats * 4)); bars = std::max (1, grid / 16);
        int own = 0; for (auto& x : h) { const int l = x.kick >= 0.4f && x.kick >= x.snare * 0.8f ? 0 : x.snare >= 0.35f ? 1 : 2; lane.push_back (l); own += l == only; } if (only >= 0 && (q.origin == "stem" || own == 0)) std::fill (lane.begin(), lane.end(), only);      // a separated track has one instrument
        double sum[16] {}, n[16] {}; for (size_t i = 0; i < h.size(); ++i) { const double b = h[i].time * k, next = i + 1 < h.size() ? h[i + 1].time * k : beats + h[0].time * k; avail.push_back (next - b); if (b >= beats - 0.01) continue; const long at = std::lround (b * 4); const double d2 = b - at * 0.25; if (std::abs (d2) < 0.09) { sum[at & 15] += d2; n[at & 15] += 1; } if (only >= 0 && lane[i] != only) continue; Ev e; e.s.beat = b; e.s.slice = (int) i; e.s.velocity = 0.8f; e.lane = lane[i]; ev.push_back (e); }
        for (int i = 0; i < 16; ++i) if (n[i] > 0) lean[i] = sum[i] / n[i]; else { double s2 = 0, m = 0; for (int j = i & 1; j < 16; j += 2) { s2 += sum[j]; m += n[j]; } lean[i] = m > 0 ? s2 / m : 0; }      // added strokes get the feel of the recording
    }
    bool has (int l) const { for (size_t i = 0; i < lane.size(); ++i) if (lane[i] == l) return true; return false; }
    float f() { return r.nextFloat(); } bool chance (float x) { return f() < x; }
    double at (int i) const { return std::max (0.0, i * 0.25 + lean[((i % 16) + 16) % 16]); }
    int find (int i, int l = -1) const { for (size_t j = 0; j < ev.size(); ++j) if ((l < 0 || ev[j].lane == l) && std::abs (ev[j].s.beat - at (i)) < 0.1) return (int) j; return -1; }
    // the clearest stroke of an instrument, long enough for its place, and not always the same one
    int choose (int l, int i, double need)
    {
        int best = -1; float top = -1e9f; const auto& h = src.info.hits; for (size_t j = 0; j < h.size(); ++j) { if (lane[j] != l) continue; const float own = l == 0 ? h[j].kick : l == 1 ? h[j].snare : h[j].hat, other = l == 0 ? h[j].snare : l == 1 ? h[j].kick : std::max (h[j].kick, h[j].snare); const bool same = (((int) std::lround (h[j].time * k * 4)) & 3) == (i & 3); const float v = own - 0.6f * other + 0.35f * h[j].strength + (avail[j] >= need - 0.03 ? 0.4f : 0.0f) + (same ? 0.1f : 0.0f) + 0.3f * f() - ((int) j == last[l] ? 0.15f : 0.0f); if (v > top) { top = v; best = (int) j; } }
        if (best >= 0) last[l] = best; return best;
    }
    bool put (int l, int i, float vel, int repeats = 1, double place = -1)
    {
        if (i < 0 || i >= grid || ! has (l)) return false; if (l == 2 && only < 0 && place < 0 && repeats == 1 && find (i) >= 0) return false;      // the recording already has its cymbals there
        if (place < 0 && find (i, l) >= 0) { if (repeats > 1) { auto& e = ev[(size_t) find (i, l)]; if (only >= 0) { e.s.repeats = repeats; e.fresh = true; return true; } } else return false; } if (l == 0 && find (i, 1) >= 0) return false;
        Ev e; e.s.beat = place >= 0 ? place : at (i); e.s.slice = choose (l, i, l == 0 ? 0.5 : 0.25); e.s.velocity = vel; e.s.repeats = repeats; e.s.over = only < 0; e.lane = l; e.fresh = true; if (e.s.slice < 0 || e.s.beat >= beats) return false; ev.push_back (e); return true;
    }
    // how loud the cymbals are behind a stroke, past its click
    float air (size_t j)
    {
        if (airs.empty()) airs.assign (src.info.hits.size(), -1); float& v = airs[j]; if (v >= 0 || src.clip == nullptr) return v; const auto& b = src.clip->audio; const double sr = src.clip->sr; const int a = (int) ((src.info.hits[j].time + 0.025) * sr), z = std::min (b.getNumSamples(), a + (int) (0.07 * sr)); double sum = 0; const float* x = b.getReadPointer (0); for (int i = std::max (a, 2); i < z; ++i) { const float d = x[i] - 2 * x[i - 1] + x[i - 2]; sum += d * d; }      // twice the difference: only the top is left
        return v = (float) std::sqrt (sum / std::max (1, z - a));
    }
    // the moment of the recording that sounds like this one without its kick or snare: the cymbals as loud as before. A snare covers them, there the usual ones are right
    int without (int slice, int i, double need)
    {
        std::vector<float> all; for (size_t j = 0; j < lane.size(); ++j) if (lane[j] == 2) all.push_back (air (j)); if (all.empty()) return -1; std::nth_element (all.begin(), all.begin() + (long) all.size() / 2, all.end()); const float aim = lane[(size_t) slice] == 0 ? air ((size_t) slice) : all[all.size() / 2]; int best = -1; float top = 1e9f;
        for (size_t j = 0; j < lane.size(); ++j) { if (lane[j] != 2 || avail[j] < need * 0.8) continue; const bool same = (((int) std::lround (src.info.hits[j].time * k * 4)) & 3) == (i & 3); const float v = std::abs (std::log2 ((air (j) + 1e-5f) / (aim + 1e-5f))) + (same ? 0.0f : 0.25f) + 0.2f * f(); if (v < top) { top = v; best = (int) j; } } return best;
    }
    bool drop (int j)
    {
        if (j < 0) return false; auto& e = ev[(size_t) j]; if (only >= 0 || e.s.over) { ev.erase (ev.begin() + j); return true; }
        // in a full loop the cymbals have to go on: another moment of the recording without this stroke takes the place
        double next = beats; for (auto& q : ev) if (! q.s.over && q.s.beat > e.s.beat + 0.01) next = std::min (next, q.s.beat); const double need = next - e.s.beat; const int s = without (e.s.slice, (int) std::lround (e.s.beat * 4), need); if (s < 0) return false; e.s.slice = s; e.lane = 2; e.fresh = true; return true;
    }
    std::vector<int> of (int l, int bar) const { std::vector<int> v; for (auto& e : ev) if (e.lane == l) { const int i = (int) std::lround (e.s.beat * 4); if (i / 16 == bar) v.push_back (i); } std::sort (v.begin(), v.end()); v.erase (std::unique (v.begin(), v.end()), v.end()); return v; }

    void apply (int style, float a, juce::int64 seed)
    {
        const int per = std::min (16, grid);
        if (style == reshuffle)
        {
            // whole beats change places where the same kind of beat stands, so kick and snare keep their roles
            const int n = (int) beats; std::vector<int> from ((size_t) n); auto kind = [&] (int b) { for (auto& e : ev) if (std::abs (e.s.beat - b) < 0.12) return e.lane; return 3; }; for (int b = 0; b < n; ++b) { from[(size_t) b] = b; if (b == 0 || ! chance (0.35f + 0.5f * a)) continue; std::vector<int> c; for (int q = 0; q < n; ++q) if (q != b && kind (q) == kind (b)) c.push_back (q); if (! c.empty()) from[(size_t) b] = c[(size_t) r.nextInt ((int) c.size())]; }
            const auto old = ev; ev.clear(); for (int b = 0; b < n; ++b) for (auto e : old) if (e.s.beat >= from[(size_t) b] - 0.12 && e.s.beat < from[(size_t) b] + 0.88) { const double was = e.s.beat; e.s.beat = std::max (0.0, e.s.beat - from[(size_t) b] + b); e.fresh = e.fresh || std::abs (was - e.s.beat) > 0.01; ev.push_back (e); } return;
        }
        if (style == fillEnd)
        {
            const int n = chance (0.5f) ? 4 : 2, l = has (1) ? 1 : has (0) ? 0 : 2, start = grid - n; if (only >= 0) ev.erase (std::remove_if (ev.begin(), ev.end(), [&] (const Ev& e) { return e.s.beat > at (start) - 0.05; }), ev.end()); for (int i = 0; i < n; ++i) if (i == 0 || i == n - 1 || chance (0.8f)) put (l, start + i, 0.35f + 0.45f * (float) (i + 1) / (float) n, i == n - 1 && chance (0.4f) ? 2 : 1); if (only < 0 && chance (0.6f)) put (0, grid - 2, 0.7f); return;
        }
        for (int bar = 0; bar * 16 < grid; ++bar)
        {
            r.setSeed (seed + style * 1000 + (bar == bars - 1 && bars > 1 && bars % 2 == 0 && a > 0.6f ? 7 : bar % 2)); const int o = bar * 16, end = std::min (grid, o + per); auto good = [&] (int i) { return i >= o && i < end; };
            if (style == kickMove) { auto v = of (0, bar); int left = 1 + (a > 0.5f && v.size() > 2 ? 1 : 0); for (int t = 0; t < 12 && left > 0 && ! v.empty(); ++t) { const int i = v[(size_t) r.nextInt ((int) v.size())]; if (i % 16 == 0 && (v.size() > 1 || bars == 1)) { if (v.size() == 1) break; continue; } static const int by[] { -1, 1, 2, -2, 3 }; const int to = i + by[r.nextInt (5)]; if (! good (to) || find (to, 0) >= 0 || find (to, 1) >= 0) continue; const int j = find (i, 0); if (j < 0 || ! drop (j)) { put (0, to, 0.75f); --left; continue; } put (0, to, 0.8f); --left; } }
            else if (style == kickMore) { static const int where[] { 10, 7, 14, 6, 3, 11, 10, 7, 2, 15, 9 }; int left = 1 + (int) std::lround (2 * a); for (int t = 0; t < 20 && left > 0; ++t) { const int i = o + where[r.nextInt (11)]; if (good (i) && put (0, i, 0.6f + 0.2f * f())) --left; } }
            else if (style == kickLess) { auto v = of (0, bar); for (int i : v) if (i % 16 != 0 && chance (0.45f + 0.4f * a)) drop (find (i, 0)); }
            else if (style == kickSync) { for (int i : of (0, bar)) if (i % 16 != 0) drop (find (i, 0)); static const int p[6][4] { { 0, 7, 10, -1 }, { 0, 3, 10, -1 }, { 0, 6, 10, 15 }, { 0, 2, 7, 10 }, { 0, 3, 6, 11 }, { 0, 7, 9, 14 } }; const auto* q = p[r.nextInt (6)]; for (int i = 0; i < 4; ++i) if (q[i] >= 0 && good (o + q[i])) put (0, o + q[i], i == 0 ? 0.8f : 0.72f); }
            else if (style == snareGhost) { static const int where[] { 7, 9, 15, 1, 3, 11, 6 }; int left = 2 + (int) std::lround (2 * a); for (int t = 0; t < 20 && left > 0; ++t) { const int i = o + where[r.nextInt (7)]; if (good (i) && find (i, 0) < 0 && put (1, i, 0.14f + 0.14f * f())) --left; } }
            else if (style == snareHalf) { if (good (o + 8)) { for (int i : of (1, bar)) if (i % 16 != 8) drop (find (i, 1)); drop (find (o + 8, 0)); put (1, o + 8, 0.8f); } }
            else if (style == hatSixteen) { for (int i = o; i < end; ++i) put (2, i, (i & 3) == 2 ? 0.6f : (i & 1) ? 0.32f + 0.12f * f() : 0.5f); }
            else if (style == hatEight) { if (only >= 0) for (int i : of (2, bar)) if (i & 1) drop (find (i, 2)); for (int i = o; i < end; i += 2) put (2, i, (i & 3) == 2 ? 0.7f : 0.5f); }
            else if (style == hatOff) { if (only >= 0) for (int i : of (2, bar)) if ((i & 3) != 2) drop (find (i, 2)); for (int i = o + 2; i < end; i += 4) put (2, i, 0.75f); }
            else if (style == hatRolls) { static const int where[] { 14, 6, 15, 11, 7, 3, 10 }; int left = 1 + (a > 0.5f); for (int t = 0; t < 12 && left > 0; ++t) { const int i = o + where[r.nextInt (7)]; if (good (i) && put (2, i, 0.45f + 0.15f * f(), 2 + r.nextInt (3))) --left; } }
            else if (style == hatTriplet) { int left = 1 + (a > 0.6f); for (int t = 0; t < 8 && left > 0; ++t) { const int b = o / 4 + (chance (0.5f) ? 3 : r.nextInt (4)); if (b * 4 >= end) continue; if (only >= 0) for (int i = 1; i < 4; ++i) drop (find (b * 4 + i, 2)); for (int i = only >= 0 ? 0 : 1; i < 3; ++i) { const double x = b + i / 3.0; bool there = false; for (auto& e : ev) there = there || (e.lane == 2 && std::abs (e.s.beat - x) < 0.06); if (! there) put (2, b * 4 + i, i == 0 ? 0.6f : 0.42f + 0.1f * f(), 1, x); } --left; } }
        }
    }
    // A stroke cut out of a track ends where the next one came. Before a longer rest that would be a hole, so one that rings out takes its place
    struct Level { float top = 0; bool cut = false; };
    Level level (size_t j) const
    {
        const auto& h = src.info.hits; const auto& b = src.clip->audio; const double sr = src.clip->sr; const int a = (int) (h[j].time * sr), z = std::min (b.getNumSamples(), a + (int) (avail[j] / k * sr)); Level v; if (a >= z) return v; const int w = std::max (1, std::min (z - a, (int) (0.01 * sr))); v.top = b.getMagnitude (a, std::min (z - a, (int) (0.05 * sr))); v.cut = b.getMagnitude (z - w, w) > v.top * 0.018f; return v;      // -35 dB
    }
    void ringOut()
    {
        if (only < 0 || src.clip == nullptr || ev.empty()) return; std::vector<Level> lev; for (size_t j = 0; j < avail.size(); ++j) lev.push_back (level (j)); auto dB = [] (float x) { return 20 * std::log10 (std::max (1e-4f, x)); };
        for (size_t n = 0; n < ev.size(); ++n)
        {
            auto& s = ev[n].s; const size_t was = (size_t) s.slice; if (s.repeats > 1 || was >= avail.size()) continue; const double gap = (n + 1 < ev.size() ? ev[n + 1].s.beat : beats + ev[0].s.beat) - s.beat; if (gap < avail[was] + 0.06 || ! lev[was].cut) continue;
            int best = -1; float top = -1e9f; for (size_t j = 0; j < src.shots.size(); ++j) { const auto& x = *src.shots[j]; const float v = -std::abs (dB (x.info.peak) - dB (lev[was].top)) - (x.origin == "open" ? 6.0f : 0.0f) - ((int) j == last[only] ? 1.0f : 0.0f); if (v > top) { top = v; best = (int) j; } }
            if (best >= 0) { last[only] = best; s.slice = kShot + best; continue; }
            for (size_t j = 0; j < avail.size(); ++j) { if (lane[j] != only) continue; const float v = -std::abs (dB (lev[j].top) - dB (lev[was].top)) - (lev[j].cut ? 24.0f * (float) std::max (0.0, 1 - avail[j] / gap) : 0.0f); if (v > top) { top = v; best = (int) j; } } if (best >= 0) s.slice = best;
        }
    }
    Pattern done()
    {
        Pattern p; p.on = true; p.beats = beats; std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.s.beat != b.s.beat ? a.s.beat < b.s.beat : a.s.over < b.s.over; }); ringOut(); for (auto& e : ev) p.steps.push_back (e.s); return p;
    }
};
}

bool rhythmFits (const Source& s, Role role, int style) { if (! s.info.isLoop || ! isDrum (role) || s.info.hits.size() < 2 || style < 0 || style >= (int) rhythmStyles().size()) return false; juce::Random r (1); const Maker m (s, role, r); const int l = rhythmStyles()[(size_t) style].lane; return l == 3 ? (style != reshuffle || m.beats >= 4) : (m.only < 0 || m.only == l) && m.has (l); }

Pattern newRhythm (const Source& s, Role role, int style, float amount, juce::Random& r)
{
    const auto seed = r.nextInt64(); juce::Random own (seed); Maker m (s, role, own); const float a = juce::jlimit (0.0f, 1.0f, amount); m.apply (style, a, seed); bool changed = false; for (auto& e : m.ev) changed = changed || e.fresh;
    if (! changed && rhythmStyles()[(size_t) style].lane == 2 && m.only < 0) m.apply (hatRolls, a, seed); return m.done();      // no gap left for more hi-hats: rolls instead
}

Pattern grooveOf (const Source& s, Role role, const Groove& g)
{
    juce::Random r (g.seed); Maker m (s, role, r); const int lanes = m.only >= 0 ? 1 << m.only : g.lanes; auto may = [&] (int l) { return (lanes >> l & 1) != 0 && m.has (l); }; const float more = juce::jlimit (0.0f, 1.0f, (g.density - 0.5f) * 2), less = juce::jlimit (0.0f, 1.0f, (0.5f - g.density) * 2);
    // ---- the idea, independent of the density: where the kick goes, and for a single instrument what it plays
    r.setSeed (g.seed + 1); r.nextInt64(); const bool other = r.nextFloat() < 0.4f; if (may (0)) m.apply (other ? kickSync : kickMove, 0.3f, g.seed + 11);
    r.setSeed (g.seed + 2); r.nextInt64(); const float pick = r.nextFloat(); if (m.only == 2 && pick < 0.75f) m.apply (pick < 0.3f ? hatEight : pick < 0.5f ? hatOff : hatSixteen, 0.5f, g.seed + 12); else if (may (1) && pick > 0.8f) m.apply (snareHalf, 0.5f, g.seed + 12);
    // ---- denser: strokes from a list whose order is fixed, the musical places first
    struct Add { int lane, at, repeats; float vel; };
    for (int bar = 0; more > 0 && bar * 16 < m.grid; ++bar)
    {
        r.setSeed (g.seed + 100 + bar % 2); r.nextInt64(); std::vector<Add> v; auto some = [&] (int l, std::initializer_list<int> where, float lo, float hi) { if (may (l)) for (int i : where) v.push_back ({ l, i, 1, lo + (hi - lo) * r.nextFloat() }); };
        some (0, { 10, 7 }, 0.62f, 0.75f); some (2, { 2, 6, 10, 14, 0, 4, 8, 12 }, 0.45f, 0.65f); some (1, { 7, 15 }, 0.14f, 0.24f); some (0, { 14, 3 }, 0.55f, 0.7f); some (2, { 3, 7, 11, 15, 5, 13 }, 0.28f, 0.4f); if (may (2)) v.push_back ({ 2, 14, 3, 0.45f }); some (1, { 9 }, 0.14f, 0.2f);
        for (size_t i = 0; i < v.size(); ++i) std::swap (v[i], v[std::min (v.size() - 1, i + (size_t) r.nextInt (4))]); int n = (int) std::lround (more * 0.75f * (float) v.size()); for (auto& q : v) { if (n-- <= 0) break; m.put (q.lane, bar * 16 + q.at, q.vel, q.repeats); }
    }
    // ---- calmer: the strokes that carry least go first, the one and the backbeat stay
    for (int bar = 0; less > 0 && bar * 16 < m.grid; ++bar)
    {
        struct Out { int lane, at; float worth; }; std::vector<Out> v; r.setSeed (g.seed + 200 + bar % 2); float dice[64]; for (float& x : dice) x = r.nextFloat();
        for (int l = 0; l < 3; ++l) { if (! may (l) || (l == 2 && m.only < 0)) continue; for (int i : m.of (l, bar)) { const int q = i % 16; if (! ((l == 0 && q == 0) || (l == 1 && (q == 4 || q == 12 || q == 8)))) v.push_back ({ l, i, ((q & 3) == 0 ? 0.9f : (q & 1) ? 0.0f : 0.45f) + 0.3f * dice[(q + l * 16) & 63] }); } }
        std::sort (v.begin(), v.end(), [] (const Out& x, const Out& y) { return x.worth < y.worth; }); const size_t n = (size_t) std::lround (less * 0.85f * (float) v.size()); for (size_t i = 0; i < n; ++i) m.drop (m.find (v[i].at, v[i].lane));
    }
    return m.done();
}
} // namespace st
