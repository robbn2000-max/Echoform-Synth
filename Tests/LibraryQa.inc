// Plays every library sound the way a musician would and reports what a careful ear would object to.
// ECHOFORM_LIBQA=<factory.json | folder>  [ECHOFORM_LIBSHARD=i/n]   (evaluated by tools/library/check_library.py)
// One TSV line per sound: index, name, category, then key=value pairs
namespace libqa
{
struct Note { int key; float vel; double on, off; };

static libcheck::Audio playNotes (EchoformProcessor& p, const std::vector<Note>& notes, double total, double sr)
{
    p.prepareToPlay (sr, 256);
    libcheck::Audio a; juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
    for (int i = 0; i < 8; ++i) { m.clear(); b.clear(); p.processBlock (b, m); }
    const int len = (int) (total * sr);
    for (int pos = 0; pos < len; pos += 256)
    {
        m.clear(); b.clear();
        // note-offs first, so that a repeated key is a new stroke
        for (auto& n : notes) { const int o = (int) (n.off * sr); if (o >= pos && o < pos + 256) m.addEvent (juce::MidiMessage::noteOff (1, n.key), o - pos); }
        for (auto& n : notes) { const int o = (int) (n.on * sr);  if (o >= pos && o < pos + 256) m.addEvent (juce::MidiMessage::noteOn (1, n.key, n.vel), o - pos); }
        p.processBlock (b, m);
        a.l.insert (a.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 256);
        a.r.insert (a.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 256);
    }
    return a;
}

static float peakOf (const libcheck::Audio& a, double from, double to, double sr)
{
    float pk = 0; const int i1 = std::min ((int) a.l.size(), (int) (to * sr));
    for (int i = (int) (from * sr); i < i1; ++i) { const float v = std::max (std::abs (a.l[(size_t) i]), std::abs (a.r[(size_t) i])); if (! std::isfinite (v)) return 1e6f; pk = std::max (pk, v); }
    return pk;
}
static float rmsOf (const libcheck::Audio& a, double from, double to, double sr)
{
    double e = 0; const int i0 = (int) (from * sr), i1 = std::min ((int) a.l.size(), (int) (to * sr));
    for (int i = i0; i < i1; ++i) e += 0.5 * (a.l[(size_t) i] * a.l[(size_t) i] + a.r[(size_t) i] * a.r[(size_t) i]);
    return (float) std::sqrt (e / std::max (1, i1 - i0));
}
// A click is a kink the sound itself does not have: largest 3rd difference within 3 ms after `t`
// against the largest one in the 60 ms before, in dB; only counted when the kink is audible.
static float clickAt (const libcheck::Audio& a, double t, double sr)
{
    auto worst = [&] (int i0, int i1) { float w = 0; for (int i = std::max (3, i0); i < std::min ((int) a.l.size(), i1); ++i) { const auto* x = a.l.data() + i; w = std::max (w, std::abs (x[0] - 3 * x[-1] + 3 * x[-2] - x[-3])); } return w; };
    const int i = (int) (t * sr); const float before = worst (i - (int) (0.06 * sr), i - 2), after = worst (i - 1, i + (int) (0.003 * sr));
    if (after < 0.004f) return 0;
    return libcheck::db (after) - libcheck::db (std::max (1e-4f, before));
}

static void run (const juce::File& src)
{
    juce::ScopedJuceInitialiser_GUI init; const double sr = 44100;
    std::vector<PresetInfo> list;
    if (src.isDirectory()) { auto files = src.findChildFiles (juce::File::findFiles, true, "*.efpreset"); files.sort(); for (auto& f : files) { PresetInfo p; if (PresetLibrary::readHeader (f, p)) list.push_back (p); } }
    else list = PresetLibrary::parseFactory (src.loadFileAsString());
    auto shard = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBSHARD", "0/1"), "/", "");
    const int si = shard[0].getIntValue(), sn = std::max (1, shard[1].getIntValue());
    EchoformProcessor p; p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, sr, 256);
    using libcheck::db;
    for (int i = si; i < (int) list.size(); i += sn)
    {
        auto& pr = list[(size_t) i];
        std::cout << i << "\t" << pr.name << "\t" << pr.category;
        if (! p.loadLibraryPreset (pr)) { std::cout << "\tloadfail=1\n"; continue; }
        const int k = pr.note; const bool drum = PresetLibrary::groupOf (pr.category) == "Drums";
        auto put = [] (const char* key, double v) { std::cout << "\t" << key << "=" << juce::String (v, 1); };

        put ("note", k);
        if (p.getParamValue ("smpOn") > 0.5f) { put ("smp", 1); if (p.getParamValue ("smpLoop") > 0.5f && p.getParamValue ("smpMode") < 0.5f) put ("rec", 1); }
        // 1. held for eight seconds, then released
        {
            auto a = playNotes (p, { { k, 0.8f, 0.0, 8.0 } }, 13.0, sr);
            put ("pk", db (peakOf (a, 0, 13, sr))); put ("pk1", db (peakOf (a, 0, 1, sr)));
            for (int s = 0; s < 8; s += 1) put (("h" + std::to_string (s)).c_str(), db (rmsOf (a, s, s + 1, sr)));
            put ("off", clickAt (a, 8.0, sr)); put ("tail", db (peakOf (a, 12.5, 13, sr)));
            double dc = 0; for (size_t q = 0; q < (size_t) (8 * sr); ++q) dc += a.l[q]; put ("dc", db (std::abs (dc) / (8 * sr)));
        }
        // 2. released at once: a short staccato stroke must neither click nor hang
        {
            auto a = playNotes (p, { { k, 0.8f, 0.0, 0.12 } }, 1.2, sr);
            put ("stOff", clickAt (a, 0.12, sr)); put ("st", db (rmsOf (a, 0, 0.12, sr)));
        }
        // 3. over the keyboard: level and pitch, two octaves down and up
        for (int d : { -24, -12, 12, 24 })
        {
            const int n = k + d; if (n < 21 || n > 105 || (drum && std::abs (d) > 12)) continue;
            auto a = playNotes (p, { { n, 0.8f, 0.0, 1.2 } }, 1.5, sr);
            const auto tag = juce::String (d);
            put (("k" + tag).toRawUTF8(), db (rmsOf (a, 0, 0.6, sr))); put (("p" + tag).toRawUTF8(), db (peakOf (a, 0, 1.5, sr)));
            if (! drum)
            {
                std::vector<float> mono (a.l.size()); for (size_t q = 0; q < mono.size(); ++q) mono[q] = 0.5f * (a.l[q] + a.r[q]);
                auto an = analyseSound (mono, sr);
                if (an.pitched) put (("c" + tag).toRawUTF8(), (an.midiNote - n) * 100.0 + an.cents);
            }
        }
        put ("k0", db (rmsOf (playNotes (p, { { k, 0.8f, 0.0, 1.2 } }, 1.5, sr), 0, 0.6, sr)));
        // 4. velocity: soft, hard, and a hard four-note chord
        put ("soft", db (rmsOf (playNotes (p, { { k, 0.25f, 0.0, 1.0 } }, 1.0, sr), 0, 0.6, sr)));
        put ("hard", db (peakOf (playNotes (p, { { k, 1.0f, 0.0, 1.5 } }, 1.5, sr), 0, 1.5, sr)));
        if (! drum) { auto a = playNotes (p, { { k, 1.0f, 0, 2 }, { k + 3, 1.0f, 0, 2 }, { k + 7, 1.0f, 0, 2 }, { k + 12, 1.0f, 0, 2 } }, 2.6, sr); put ("chord", db (peakOf (a, 0, 2.6, sr))); }
        // 5. fast repeats of the same key (sixteenths at 150 bpm): no clicks, no build-up
        {
            std::vector<Note> n; for (int q = 0; q < 12; ++q) n.push_back ({ k, 0.9f, q * 0.1, q * 0.1 + 0.07 });
            auto a = playNotes (p, n, 1.4, sr); float c = 0; for (int q = 4; q < 12; ++q) c = std::max (c, clickAt (a, q * 0.1 + 0.07, sr));
            put ("rep", db (peakOf (a, 0, 1.4, sr))); put ("repOff", c);
        }
        std::cout << "\n" << std::flush;
    }
}

// Aliasing: the same note at 44.1 kHz and at four times that rate. Whatever only the slow version contains was folded
// back from above the audible range. Noise, drift, random LFO and effects are switched off, they never repeat.
// ECHOFORM_LIBALIAS=<factory.json>  ->  index, name, category, worst alias level in dB below the sound, key it was found at
static std::vector<double> spectrum (const std::vector<float>& x, int order)
{
    juce::dsp::FFT fft (order); const int N = 1 << order; std::vector<double> p ((size_t) N / 2, 0.0); std::vector<float> b ((size_t) N * 2);
    int frames = 0;
    for (size_t pos = 0; pos + (size_t) N <= x.size(); pos += (size_t) N / 2, ++frames)
    {
        std::fill (b.begin(), b.end(), 0.0f); for (int i = 0; i < N; ++i) b[(size_t) i] = x[pos + (size_t) i] * (0.5f - 0.5f * std::cos (kTwoPi * i / N));
        fft.performFrequencyOnlyForwardTransform (b.data()); for (size_t i = 0; i < p.size(); ++i) p[i] += (double) b[i] * b[i] / ((double) N * N);
    }
    for (auto& v : p) v /= std::max (1, frames);
    return p;
}

static void runAlias (const juce::File& src)
{
    juce::ScopedJuceInitialiser_GUI init; const auto list = PresetLibrary::parseFactory (src.loadFileAsString());
    auto shard = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBSHARD", "0/1"), "/", "");
    const int si = shard[0].getIntValue(), sn = std::max (1, shard[1].getIntValue());
    for (int i = si; i < (int) list.size(); i += sn)
    {
        auto& pr = list[(size_t) i]; std::map<juce::String, float> v; for (auto& d : paramDefs()) v[d.id] = d.def; for (auto& [id, x] : pr.values) v[id] = x;
        v["oscANoise"] = v["oscBNoise"] = v["drift"] = 0; if (v["lfoWave"] > 3.5f) v["lfoWave"] = 0;
        const auto sp = makeSynthParams ([&v] (const char* id) { return v[id]; });
        double worst = -120; int key = 0;
        for (int d : { 0, 12, 24 })
        {
            const int n = pr.note + d; if (n > 100) continue;
            std::vector<float> lo (33000), hi (132000);
            SynthEngine::renderNote (sp, n, 0.8f, (int) lo.size(), (int) lo.size(), 44100, lo.data()); SynthEngine::renderNote (sp, n, 0.8f, (int) hi.size(), (int) hi.size(), 176400, hi.data());
            const auto a = spectrum (lo, 13), b = spectrum (hi, 15); double sum = 0, bad = 0;
            for (int k = 6; k < 3000; ++k)      // up to 16 kHz
            {
                double ref = 0; for (int q = -5; q <= 5; ++q) ref = std::max (ref, b[(size_t) (k + q)]);
                sum += a[(size_t) k]; if (a[(size_t) k] > ref * 4) bad += a[(size_t) k] - ref;
            }
            const double r = 10 * std::log10 (std::max (1e-12, bad / std::max (1e-20, sum))); if (r > worst) { worst = r; key = n; }
        }
        std::cout << i << "\t" << pr.name << "\t" << pr.category << "\t" << juce::String (worst, 1) << "\t" << key << "\n" << std::flush;
    }
}

// Processor load of the most demanding sounds: eight held keys, as a share of real time on one core. ECHOFORM_LIBCPU=<factory.json>
static void runCpu (const juce::File& src)
{
    juce::ScopedJuceInitialiser_GUI init; const auto list = PresetLibrary::parseFactory (src.loadFileAsString());
    EchoformProcessor p; p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, 44100, 256); std::vector<std::pair<double, juce::String>> r;
    for (size_t i = 0; i < list.size(); i += 5)
    {
        p.loadLibraryPreset (list[i]); std::vector<Note> n; for (int k : { 0, 3, 7, 10, 12, 15, 19, 24 }) n.push_back ({ juce::jlimit (0, 120, list[i].note + k), 0.8f, 0.0, 1.0 });
        const auto t = juce::Time::getMillisecondCounterHiRes(); playNotes (p, n, 1.0, 44100); r.push_back ({ (juce::Time::getMillisecondCounterHiRes() - t) / 10.0, list[i].category + " " + list[i].name });
    }
    std::sort (r.rbegin(), r.rend()); double sum = 0; for (auto& x : r) sum += x.first;
    std::cout << "average " << sum / (double) r.size() << " %\n"; for (size_t i = 0; i < 12; ++i) std::cout << juce::String (r[i].first, 1) << " %  " << r[i].second << "\n";
}
} // namespace libqa
