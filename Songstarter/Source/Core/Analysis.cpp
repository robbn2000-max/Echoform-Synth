#include "Analysis.h"

namespace st
{
static const char* const kNames[12] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
juce::String Key::text() const { return root < 0 ? juce::String ("--") : juce::String (kNames[root]) + (mode == Mode::minor ? T (" Moll") : T (" Dur")); }

Key Key::fromText (const juce::String& t)
{
    Key k; auto s = t.trim(); if (s.isEmpty()) return k; static const int base[7] { 9, 11, 0, 2, 4, 5, 7 };
    const auto c = juce::CharacterFunctions::toUpperCase (s[0]); if (c < 'A' || c > 'H') return k;
    int r = c == 'H' ? 11 : base[c - 'A']; s = s.substring (1);
    if (s.startsWithChar ('#') || s.startsWith (T ("♯"))) { ++r; s = s.substring (1); } else if (s.startsWithChar ('b') && ! s.startsWith ("bass")) { --r; s = s.substring (1); }
    s = s.trim().toLowerCase(); while (s.startsWithChar ('-') || s.startsWithChar ('_')) s = s.substring (1);
    if (s.isEmpty() || s == "maj" || s == "major" || s == "dur") k.mode = Mode::major; else if (s == "m" || s == "min" || s == "minor" || s == "moll") k.mode = Mode::minor; else return k;
    k.root = (r + 12) % 12; k.confidence = 1; return k;
}

int semitonesBetween (const Key& from, const Key& to)
{
    if (! from.known() || ! to.known()) return 0;
    int target = to.root; if (from.mode != to.mode) target += from.mode == Mode::minor ? 9 : 3;      // the relative key has the same notes
    int d = ((target - from.root) % 12 + 12) % 12; return d > 6 ? d - 12 : d;
}

static const char* const kRoleIds[kRoles] { "drums", "kick", "snare", "hat", "percussion", "bass", "chords", "lead", "pad", "vocal", "guitar", "piano", "fx", "mix", "other" };
static const char* const kRoleNames[kRoles] { "Drums", "Kick", "Snare", "Hi-Hat", "Percussion", "Bass", "Akkorde", "Melodie", "Fläche", "Stimme", "Gitarre", "Piano", "FX", "Ganzer Mix", "Sonstiges" };
juce::String roleName (Role r) { return T (kRoleNames[(int) r]); }
juce::String roleId (Role r) { return kRoleIds[(int) r]; }
Role roleFromId (const juce::String& s) { for (int i = 0; i < kRoles; ++i) if (s == kRoleIds[i]) return (Role) i; return Role::other; }

NameHints hintsFromName (const juce::String& fileName)
{
    NameHints h; const auto low = fileName.toLowerCase(); juce::StringArray w; w.addTokens (fileName, "_- .()[]", ""); w.removeEmptyStrings(); const int n = w.size();
    for (int i = 0; i < n; ++i)
    {
        const auto t = w[i].toLowerCase();
        if (t.endsWith ("bpm") && t.length() > 3) { const double v = t.dropLastCharacters (3).getDoubleValue(); if (v >= 40 && v <= 240) h.bpm = v; }
        else if (t == "bpm" && i > 0) { const double v = w[i - 1].getDoubleValue(); if (v >= 40 && v <= 240) h.bpm = v; }
    }
    if (h.bpm == 0) for (int i = 0; i < n; ++i) if (w[i].containsOnly ("0123456789") && w[i].length() >= 2 && w[i].length() <= 3) { const int v = w[i].getIntValue(); if (v >= 55 && v <= 220) { h.bpm = v; break; } }
    // the key usually stands at the end; single letters further in front are more likely part of the title
    for (int i = n; --i >= 0;)
    {
        auto t = w[i]; if (i + 1 < n && t.length() <= 2) { const auto next = w[i + 1].toLowerCase(); if (next == "min" || next == "minor" || next == "maj" || next == "major") t << next; }
        if (i < n - 4 && t.length() <= 2) continue;                                   // further in front only with "min" or "maj"
        if (t.length() == 1 && ! juce::CharacterFunctions::isUpperCase (t[0])) continue; if (t.toLowerCase() == "am" && i < n - 2) continue;
        if (const auto k = Key::fromText (t); k.known()) { h.key = k; h.rootOnly = t.length() == 1 || (t.length() == 2 && (t[1] == '#' || t[1] == 'b')); break; }
    }
    auto has = [&] (std::initializer_list<const char*> l) { for (auto* x : l) if (low.contains (x)) return true; return false; };
    h.songstarter = has ({ "songstarter", "song_starter", "song starter", "starter" }); h.loop = has ({ "loop", "break", "groove", "top" }) || h.songstarter; h.oneShot = has ({ "one_shot", "oneshot", "one shot", "one-shot" });
    if (h.songstarter) h.role = Role::mix;
    else if (has ({ "drum_loop", "drums_", "kick_snare", "kick snare" }) && ! has ({ "perc_loop" })) h.role = Role::drums;
    else if (has ({ "hihat", "hi_hat", "hi-hat", "hi hat", "hat_", "hats", "_hh", "ride", "cymbal" })) h.role = Role::hat;
    else if (has ({ "drum", "break", "beat", "full_loop", "kick_snare", "kit_" })) h.role = Role::drums;
    else if (has ({ "kick", "_bd" })) h.role = Role::kick; else if (has ({ "snare", "clap", "rimshot", "_rim" })) h.role = Role::snare;
    else if (has ({ "perc", "shaker", "conga", "bongo", "tamb", "top_loop", "tops", "stadium", "darbuka", "tabla", "sticks", "roller", "rhythmic" })) h.role = Role::percussion;
    else if (has ({ "bass", "808", "_sub" })) h.role = Role::bass; else if (has ({ "vocal", "vox", "choir", "chant", "acapella", "rap" })) h.role = Role::vocal;
    else if (has ({ "guitar", "gtr" })) h.role = Role::guitar; else if (has ({ "piano", "keys", "rhodes", "wurli", "ep_" })) h.role = Role::piano;
    else if (has ({ "pad", "string", "atmos", "drone", "violin", "viola", "cello", "quartet", "erhu", "orchestral", "texture" })) h.role = Role::pad; else if (has ({ "chord", "organ", "stab" })) h.role = Role::chords;
    else if (has ({ "lead", "melod", "arp", "pluck", "flute", "brass", "synth", "bell", "horn", "sax", "guzheng", "shamisen", "dizi", "yangqin", "koto", "sitar", "kalimba", "music_loop", "resampled", "sample_", "vinyl_loop", "reworked" })) h.role = Role::lead; else if (has ({ "fx", "riser", "impact", "sweep", "foley" })) h.role = Role::fx;
    static const std::pair<const char*, const char*> genres[] { { "boom_bap", "Boom Bap" }, { "boombap", "Boom Bap" }, { "boom bap", "Boom Bap" }, { "trap", "Trap" }, { "drill", "Drill" }, { "synthwave", "Synthwave" }, { "metal", "Metal" }, { "lofi", "Lo-Fi" }, { "lo_fi", "Lo-Fi" }, { "lo-fi", "Lo-Fi" }, { "hiphop", "Rap" }, { "hip_hop", "Rap" }, { "hip hop", "Rap" }, { "hip-hop", "Rap" }, { "rap", "Rap" }, { "soul", "Soul" }, { "funk", "Funk" }, { "jazz", "Jazz" }, { "rock", "Rock" }, { "house", "House" }, { "techno", "Techno" }, { "dnb", "Drum and Bass" }, { "rnb", "R&B" }, { "cinematic", "Cinematic" }, { "pop", "Pop" } };
    for (auto& g : genres) if (low.contains (g.first)) { h.genre = g.second; break; }
    return h;
}

// ---------------------------------------------------------------------------------------------------------------- hits
std::vector<Hit> findHits (const std::vector<float>& x, double sr, float sensitivity)
{
    std::vector<Hit> out; const int n = (int) x.size(); if (n < 256) return out;
    Stft st (10, 8); const int fr = st.frames (n), bins = st.bins; const double hz = sr / st.size; std::vector<std::complex<float>> s ((size_t) bins);
    float top = 1e-9f; for (auto v : x) top = std::max (top, std::abs (v));
    // rise of the level in 40 bands, each on a logarithmic scale and against the loudest neighbour, so vibrato does not count
    constexpr int nb = 40; std::vector<int> edge; for (int i = 0; i <= nb; ++i) edge.push_back (juce::jlimit (i, bins - 1, (int) std::lround (35.0 * std::pow (std::min (17000.0, sr * 0.45) / 35.0, i / (double) nb) / hz)));
    for (int i = 1; i <= nb; ++i) edge[(size_t) i] = std::max (edge[(size_t) i], edge[(size_t) i - 1] + 1);
    std::vector<float> mag ((size_t) (fr * nb)), flux ((size_t) fr, 0.0f);
    for (int f = 0; f < fr; ++f) { st.forward (x.data(), n, f, s.data()); for (int b = 0; b < nb; ++b) { float e = 0; for (int k = edge[(size_t) b]; k < std::min (bins, edge[(size_t) b + 1]); ++k) e += std::norm (s[(size_t) k]); mag[(size_t) (f * nb + b)] = std::log10 (1.0f + 1.0e4f * e / (top * top * 2000.0f)); } }
    const int lag = 3; for (int f = 0; f < fr; ++f) { float v = 0; for (int b = 0; b < nb; ++b) { float p = 0; for (int q = std::max (0, b - 1); q <= std::min (nb - 1, b + 1); ++q) p = std::max (p, f < lag ? 0.0f : mag[(size_t) ((f - lag) * nb + q)]); v += std::max (0.0f, mag[(size_t) (f * nb + b)] - p); } flux[(size_t) f] = v / nb; }
    float fmax = *std::max_element (flux.begin(), flux.end()); if (fmax < 1e-5f) return out;
    const double fps = sr / st.hop; const int pre = std::max (1, (int) (0.03 * fps)), wide = std::max (2, (int) (0.12 * fps)), gap = (int) (0.045 * fps); int last = -1000; const float add = fmax * (0.16f - 0.13f * sensitivity);
    for (int f = 0; f < fr; ++f)
    {
        const float v = flux[(size_t) f]; if (v < add) continue; bool peak = true; for (int j = std::max (0, f - pre); j <= std::min (fr - 1, f + pre) && peak; ++j) peak = flux[(size_t) j] < v || (flux[(size_t) j] == v && j >= f);
        if (! peak) continue; double m = 0; int c = 0; for (int j = std::max (0, f - wide); j <= std::min (fr - 1, f + wide); ++j) { m += flux[(size_t) j]; ++c; }
        if (v < m / c * 1.35 + add * 0.5f || f - last < gap) continue; last = f;
        // where the attack begins, to the sample: the first point that leaves the level just before it
        const int centre = std::max (0, st.centre (f)), a = std::max (0, centre - (int) (0.016 * sr)), b = std::min (n, centre + (int) (0.012 * sr)), w = std::max (4, (int) (0.0007 * sr)); int at = centre;
        {
            float floorLevel = 1e-5f * top, pk = 0; const int lead = std::min (b - a, (int) (0.004 * sr)); for (int i = std::max (0, a - lead); i < (a == 0 ? 0 : a + lead / 2); ++i) floorLevel = std::max (floorLevel, std::abs (x[(size_t) i])); for (int i = a; i < b; ++i) pk = std::max (pk, std::abs (x[(size_t) i]));
            if (pk > floorLevel * 1.4f) { const float thr = floorLevel + 0.12f * (pk - floorLevel); for (int i = a; i < b; ++i) if (std::abs (x[(size_t) i]) > thr) { at = i; break; } at = std::max (0, at - w); }
            else { float best = 0; for (int i = a + w; i + w < b; i += 4) { float e0 = 0, e1 = 0; for (int j = 1; j < w; ++j) { const float d0 = x[(size_t) (i - j)] - x[(size_t) (i - j - (i - j > 0 ? 1 : 0))], d1 = x[(size_t) (i + j)] - x[(size_t) (i + j - 1)]; e0 += d0 * d0; e1 += d1 * d1; } const float r = (e1 + 1e-9f) / (e0 + 1e-9f); if (r > best && e1 > 1e-8f) { best = r; at = i; } } }
        }
        Hit h; h.time = at / sr; h.strength = v; out.push_back (h);
    }
    // what was hit: energy the stroke adds in the ranges of kick, snare and hi-hat
    // (kick and body of the snare need the longer window, they are still falling in pitch when the attack is over)
    Stft shortWin (11, 4), longWin (12, 4); std::vector<std::complex<float>> p ((size_t) longWin.bins); std::vector<float> win ((size_t) longWin.size); float best = 1e-9f; std::vector<std::array<float, 5>> en;
    auto bands = [&] (Stft& w, int start, bool low, std::array<float, 5>& e)
    {
        for (int i = 0; i < w.size; ++i) { const int j = start + i; win[(size_t) i] = j >= 0 && j < n ? x[(size_t) j] : 0.0f; } w.forward (win.data(), w.size, w.frameAt (w.size / 2), p.data()); const double bh = sr / w.size; const float scale = 2048.0f / (float) w.size;
        for (int k = 1; k < w.bins; ++k) { const double q = k * bh; const int b = q < 125 ? 0 : q < 320 ? 1 : q < 1800 ? 2 : q < 6500 ? 3 : 4; if ((b < 2) == low) e[(size_t) b] += std::norm (p[(size_t) k]) * scale; }
    };
    for (auto& h : out)
    {
        std::array<float, 5> a {}, b {}; const int at = (int) (h.time * sr), pre2 = (int) (0.004 * sr);
        for (auto* w : { &shortWin, &longWin }) { const bool low = w == &longWin; bands (*w, at - pre2, low, a); bands (*w, at - w->size - pre2 / 2, low, b); }
        for (size_t i = 0; i < 5; ++i) a[i] = std::max (0.0f, a[i] - 0.7f * b[i]); en.push_back (a); best = std::max (best, a[0] + a[1] + a[2] + a[3] + a[4]);
    }
    std::array<float, 5> mx {}; for (auto& e : en) for (size_t i = 0; i < 5; ++i) mx[i] = std::max (mx[i], e[i]);
    for (size_t i = 0; i < out.size(); ++i)
    {
        auto& h = out[i]; const auto& e = en[i]; const float sum = e[0] + e[1] + e[2] + e[3] + e[4] + 1e-12f; auto level = [&] (float v, float top2) { return juce::jlimit (0.0f, 1.0f, std::sqrt (v / (top2 + 1e-12f))); };
        const float body = (e[0] + 0.5f * e[1]) / sum, noise = (e[2] + e[3]) / sum, air = e[4] / sum;
        h.strength = juce::jlimit (0.05f, 1.0f, std::sqrt (sum / best));
        const float low = level (e[0] + 0.4f * e[1], mx[0] + 0.4f * mx[1]); h.kick = (body > 0.45f || low > 0.6f) && e[0] > 0.12f * e[1] ? low : 0.0f;
        const float sn = level (e[3] + 0.5f * e[2], mx[3] + 0.5f * mx[2]); h.snare = sn > 0.35f && noise > 0.12f && e[1] + e[2] > 0.25f * e[4] ? sn : 0.0f;
        h.hat = air < 0.025f ? 0.0f : air > 0.35f || (level (e[4], mx[4]) > 0.45f && h.snare < 0.5f) ? std::pow (level (e[4], mx[4]), air > 0.35f ? 0.5f : 1.0f) : 0.0f;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------- key
double keyFit (const float* c, const Key& k)
{
    static const double maj[12] { 0.748, 0.060, 0.488, 0.082, 0.670, 0.460, 0.096, 0.715, 0.104, 0.366, 0.057, 0.400 }, mnr[12] { 0.712, 0.084, 0.474, 0.618, 0.049, 0.460, 0.105, 0.747, 0.404, 0.067, 0.133, 0.330 };   // Temperley, after Kostka and Payne
    double mean = 0, pm = 0, a = 0, b = 0, d = 0; const auto* p = k.mode == Mode::major ? maj : mnr; for (int i = 0; i < 12; ++i) { mean += c[i] / 12.0; pm += p[i] / 12.0; }
    for (int i = 0; i < 12; ++i) { const double u = c[(i + k.root) % 12] - mean, v = p[i] - pm; a += u * v; b += u * u; d += v * v; } return a / std::sqrt (b * d + 1e-18);
}
Key keyFromChroma (const float* c)
{
    Key k; double best = -2, second = -2, other = -2, mean = 0; for (int i = 0; i < 12; ++i) mean += c[i] / 12.0; if (mean <= 0) return k;
    for (int m = 0; m < 2; ++m) for (int r = 0; r < 12; ++r) { Key t; t.root = r; t.mode = m == 0 ? Mode::major : Mode::minor; const double q = keyFit (c, t); if (q > best) { second = best; best = q; k = t; } else second = std::max (second, q); }
    for (int m = 0; m < 2; ++m) for (int r = 0; r < 12; ++r) { Key t; t.root = r; t.mode = m == 0 ? Mode::major : Mode::minor; if (semitonesBetween (k, t) != 0) other = std::max (other, keyFit (c, t)); }
    k.confidence = (float) juce::jlimit (0.0, 1.0, (best - second) * 5.0 + std::max (0.0, best - 0.5)); k.lead = (float) (best - other); return k;
}

Key findKey (const std::vector<float>& x, double sr, float* centsOut)
{
    Stft st (sr > 60000 ? 14 : 13, 4); const int n = (int) x.size(), fr = st.frames (n); std::vector<std::complex<float>> s ((size_t) st.bins); std::vector<float> mag ((size_t) st.bins); struct Peak { double semi; float w; }; std::vector<Peak> peaks;
    const double hz = sr / st.size;
    for (int f = 0; f < fr; ++f)
    {
        st.forward (x.data(), n, f, s.data()); float top = 0; for (int k = 0; k < st.bins; ++k) { mag[(size_t) k] = std::abs (s[(size_t) k]); if (k * hz < 5000) top = std::max (top, mag[(size_t) k]); } if (top < 1e-3f) continue;
        for (int k = std::max (2, (int) (50 / hz)); k * hz < 2400 && k + 2 < st.bins; ++k)
        {
            const float m = mag[(size_t) k]; if (m < top * 0.02f || m <= mag[(size_t) k - 1] || m < mag[(size_t) k + 1]) continue;
            // a peak stands out from its surroundings; drums and noise do not
            float around = 0; int c = 0; for (int j = std::max (1, k - 9); j <= std::min (st.bins - 1, k + 9); ++j) if (std::abs (j - k) > 3) { around += mag[(size_t) j]; ++c; } if (m < 2.5f * around / (float) std::max (1, c)) continue;
            const double a = std::log (mag[(size_t) k - 1] + 1e-12), b = std::log (m + 1e-12), d = std::log (mag[(size_t) k + 1] + 1e-12), off = 0.5 * (a - d) / (a - 2 * b + d); const double freq = (k + off) * hz;
            peaks.push_back ({ 69.0 + 12.0 * std::log2 (freq / 440.0), std::pow (m / top, 0.6f) * (float) (freq < 130 ? 0.8 : 1.0 / (1.0 + freq / 1500.0)) });
        }
    }
    double re = 0, im = 0; for (auto& p : peaks) { const double ph = (p.semi - std::floor (p.semi)) * juce::MathConstants<double>::twoPi; re += p.w * std::cos (ph); im += p.w * std::sin (ph); }
    const double tune = std::atan2 (im, re) / juce::MathConstants<double>::twoPi; if (centsOut != nullptr) *centsOut = (float) (100 * tune);
    float chroma[12] {}; for (auto& p : peaks) { const double q = p.semi - tune; const int i = (int) std::lround (q); const double d = q - i; for (int h = 0; h < 1; ++h) chroma[((i % 12) + 12) % 12] += p.w * (float) std::exp (-d * d * 18); }
    return keyFromChroma (chroma);
}

// ---------------------------------------------------------------------------------------------------------------- tempo
double findTempo (const std::vector<float>& x, double sr, double* beatsOut)
{
    const int n = (int) x.size(); const double len = n / sr; if (beatsOut != nullptr) *beatsOut = 0; if (len < 0.8) return 0;
    const auto hits = findHits (x, sr, 0.7f); if (hits.size() < 2) return 0;
    // how well do the hits lie on a grid of sixteenths? Both whole-bar cuts and free tempi are tried.
    auto fit = [&] (double bpm, double origin) { const double g = 15.0 / bpm; double s = 0, w = 0; for (auto& h : hits) { const double p = (h.time - origin) / g, d = (p - std::round (p)) * g; const long k = std::lround (p); const double weight = h.strength * (k % 2 == 0 ? 1.0 : 0.85); s += weight * std::exp (-d * d / (2 * 0.011 * 0.011)); w += h.strength; } return s / std::max (1e-9, w); };
    auto prior = [] (double b) { const double l = std::log2 (b / 102.0); return std::exp (-l * l / (2 * 0.55 * 0.55)); };
    double best = -1, bpm = 0, beats = 0;
    for (int bars = 1; bars <= 32; ++bars) { if (bars > 2 && bars % 2 != 0) continue; const double b = bars * 240.0 / len; if (b < 58 || b > 190) continue; const double q = (fit (b, 0) + (bars % 4 == 0 || bars <= 2 ? 0.12 : 0.05)) * (0.55 + 0.45 * prior (b)); if (q > best) { best = q; bpm = b; beats = bars * 4; } }
    const double origin = hits.front().time; double freeBest = -1, freeBpm = 0;
    for (double b = 60; b < 180; b *= 1.0015) { const double q = fit (b, origin) * (0.55 + 0.45 * prior (b)); if (q > freeBest) { freeBest = q; freeBpm = b; } }
    if (bpm == 0 || freeBest > best * 1.3) { bpm = freeBpm; beats = 0; }
    if (beatsOut != nullptr) *beatsOut = beats; return bpm;
}

Analysis analyse (const Buffer& b, double sr, const juce::String& name)
{
    Analysis a; const auto hint = hintsFromName (name); const auto x = toMono (b); const double len = x.size() / sr; double e = 0; for (auto v : x) { a.peak = std::max (a.peak, std::abs (v)); e += v * v; } a.rms = (float) std::sqrt (e / std::max<size_t> (1, x.size()));
    a.role = hint.role; a.hits = findHits (x, sr); double beats = 0; a.bpm = hint.bpm;
    if (a.bpm > 0)
    {
        // whole bars, as far as the length allows; packs often leave a tail after the last bar
        const double q = len * a.bpm / 60.0, bar = std::round (q / 4) * 4; beats = bar >= 4 && std::abs (q - bar) < 0.12 ? bar : (std::abs (q - std::round (q)) < 0.03 && q > 0.9 ? std::round (q) : std::floor (q / 4 + 0.02) * 4); a.tempoFromName = true;
    }
    else if (! hint.oneShot) a.bpm = findTempo (x, sr, &beats);
    if (a.bpm > 0 && beats == 0) beats = std::max (4.0, std::floor (len * a.bpm / 240.0 + 0.02) * 4);
    // a long sound that is still going when the file ends was cut to length, so it is a loop even with few strokes in it
    double last = 0; const size_t tail = std::min (x.size(), (size_t) (0.06 * sr)); for (size_t i = x.size() - tail; i < x.size(); ++i) last += x[i] * x[i]; const bool cut = len > 2.5 && std::sqrt (last / std::max<size_t> (1, tail)) > 0.12 * a.rms;
    a.isLoop = ! hint.oneShot && a.bpm > 0 && beats >= 1 && len > 0.9 && (hint.loop || hint.bpm > 0 || a.hits.size() >= 3 || cut); a.beats = beats; a.loopSeconds = a.isLoop ? beats * 60.0 / a.bpm : len;
    // the stroke at the very end belongs to the next round, where it is found again
    if (a.isLoop) while (! a.hits.empty() && a.hits.back().time > a.loopSeconds - (a.hits.front().time < 0.02 ? 0.03 : 0.0105)) a.hits.pop_back();
    if (hint.key.known()) { a.key = hint.key; a.keyFromName = true; const auto heard = findKey (x, sr, &a.cents);
        // "F" alone says nothing about major or minor: the recording decides, and a bass line counts as minor unless it is clear
        if (hint.rootOnly) a.key.mode = heard.root == a.key.root && heard.mode == Mode::major && a.role != Role::bass ? Mode::major : Mode::minor; } else if (! isDrum (a.role)) { a.key = findKey (x, sr, &a.cents); if (a.key.confidence < 0.08f) a.key.root = -1; }
    if (a.role == Role::other && ! a.hits.empty())
    {
        float k = 0, s = 0, h = 0; for (auto& q : a.hits) { k += q.kick; s += q.snare; h += q.hat; } const float t0 = k + s + h + 1e-6f; const bool tonal = a.key.known() && a.key.confidence > 0.25f && h / t0 < 0.75f; int nk = 0, ns = 0; for (auto& q : a.hits) { nk += q.kick > 0.5f; ns += q.snare > 0.5f; } if (tonal && nk > 2 && ns > 2 && a.hits.size() > 12) a.role = Role::mix;
        if (! tonal) { const float t = k + s + h + 1e-6f; a.role = h / t > 0.75f ? Role::hat : k / t > 0.8f ? Role::kick : s / t > 0.8f ? Role::snare : Role::drums; a.key = {}; }
    }
    return a;
}
} // namespace st
