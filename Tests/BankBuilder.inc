// Builds a preset bank from audio files on this computer.
// ECHOFORM_BANK=<plan.tsv>  ECHOFORM_BANKOUT=<folder>  [ECHOFORM_LIBSHARD=i/n]  [ECHOFORM_PACKQ=0..2]
// Plan, one sound per line: file, mode, name, category, genres, worlds, classics, tags, root pitch class (-1 = detect),
//                           loudness dB, peak dB, longest part to keep in s
// Modes: synth  = recreate the sound with the synthesizer        phrase = sampler, plays the whole recording in a loop
//        shot   = sampler, plays the recording once              pad    = sampler, granular, holds the steadiest moment of the recording
// Output (TSV): name, mode, category, match score, note, loudness, peak, length, centroid
namespace bank
{
struct Steady { int from = 0, len = 0; };

// the loudest stretch whose level and spectrum change the least
static Steady steadiest (const juce::AudioBuffer<float>& a, double sr, double secs)
{
    const int hop = (int) (sr * 0.05), len = (int) (sr * secs), n = a.getNumSamples();
    if (n <= len + hop) return { 0, n };
    std::vector<float> lv, zc;
    for (int i = 0; i + hop <= n; i += hop)
    {
        double e = 0; int z = 0;
        for (int j = i; j < i + hop; ++j)
        {
            const float v = a.getSample (0, j); e += v * v;
            if (j > i && (v > 0) != (a.getSample (0, j - 1) > 0)) ++z;
        }
        lv.push_back (libcheck::db (std::sqrt (e / hop))); zc.push_back ((float) std::log2 (1.0 + z));
    }
    const int w = len / hop; float best = 1.0e9f; Steady s { 0, len };
    const float loudest = *std::max_element (lv.begin(), lv.end());
    for (int i = 0; i + w <= (int) lv.size(); ++i)
    {
        float m = 0, z = 0; for (int j = 0; j < w; ++j) { m += lv[(size_t) (i + j)]; z += zc[(size_t) (i + j)]; } m /= w; z /= w;
        float d = 0; for (int j = 0; j < w; ++j) d += std::abs (lv[(size_t) (i + j)] - m) + 4.0f * std::abs (zc[(size_t) (i + j)] - z);
        const float cost = d / w + 0.4f * (loudest - m);
        if (cost < best) { best = cost; s.from = i * hop; }
    }
    return s;
}

// A key must sound at once: silence before the first sound is cut off, or in a loop moved behind the end, so the bar keeps its length.
static void dropLeadIn (juce::AudioBuffer<float>& b, double sr, bool loop)
{
    const int hop = std::max (1, (int) (sr * 0.005)), n = b.getNumSamples();
    const float gate = b.getMagnitude (0, n) * 0.02f;
    int at = 0; while (at + hop < n && b.getMagnitude (at, hop) < gate) at += hop;
    at = std::max (0, at - hop);
    if (at < (int) (sr * 0.015)) return;
    juce::AudioBuffer<float> x (b.getNumChannels(), loop ? n : n - at);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        x.copyFrom (ch, 0, b, ch, at, n - at);
        if (loop) x.copyFrom (ch, n - at, b, ch, 0, at);
    }
    b = x;
}

static int nearestTo (int target, int pitchClass)
{
    int n = target - 6; while (((n % 12) + 12) % 12 != pitchClass) ++n;
    return n;
}

static void build (const juce::File& plan)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_BANKOUT", {}));
    const int quality = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKQ", "2").getIntValue();
    auto sh = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_LIBSHARD", "0/1"), "/", "");
    const double sr = 44100.0;
    juce::StringArray lines; lines.addLines (plan.loadFileAsString());
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (int i = sh[0].getIntValue(); i < lines.size(); i += sh[1].getIntValue())
    {
        auto c = juce::StringArray::fromTokens (lines[i], "\t", "");
        if (c.size() < 12) continue;
        const juce::File file (c[0]); const auto mode = c[1];
        PresetInfo meta; meta.name = c[2]; meta.category = c[3];
        meta.genres = juce::StringArray::fromTokens (c[4], "|", ""); meta.worlds = juce::StringArray::fromTokens (c[5], "|", "");
        meta.classics = juce::StringArray::fromTokens (c[6], "|", ""); meta.tags = juce::StringArray::fromTokens (c[7], " ", "");
        const int pc = c[8].getIntValue(); const float loud = c[9].getFloatValue(), peak = c[10].getFloatValue();
        EchoformProcessor p; p.setNonRealtime (true); p.setPlayConfigDetails (0, 2, sr, 512); p.prepareToPlay (sr, 512);
        juce::String err; int score = -1; double recorded = 0;
        for (auto* id : { "reverbMix", "delayMix", "chorusMix" }) p.setParamValue (id, 0);
        const char* level = "synthLevel";
        if (mode == "synth")
        {
            if (! p.importReference (file, err)) { std::cerr << meta.name << ": " << err << "\n"; continue; }
            const auto a = p.getReferenceAnalysis();
            p.startMatching (quality);
            while (p.getMatcher().running()) juce::Thread::sleep (10);
            if (p.getMatcher().results().empty()) { std::cerr << meta.name << ": no match\n"; continue; }
            p.applyMatchResult (0);
            p.setParamValue ("smpOn", 0); p.setParamValue ("bassOn", 0); p.setParamValue ("synthOn", 1);
            meta.note = a.pitched ? a.midiNote : 60; meta.hold = (float) juce::jlimit (0.1, 3.0, (double) a.holdTime);
            std::vector<float> r;
            playAndMeasure (p, meta.note, sr, &r, a.holdTime, a.duration + 0.05);
            score = compareSounds (p.getReferenceMono(), p.getReferenceRate(), r, sr);
        }
        else
        {
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
            if (! rd) { std::cerr << meta.name << ": cannot read\n"; continue; }
            juce::AudioBuffer<float> b ((int) rd->numChannels, (int) std::min (rd->lengthInSamples, (juce::int64) (c[11].getDoubleValue() * rd->sampleRate)));
            rd->read (&b, 0, b.getNumSamples(), 0, true, true);
            if (mode == "pad")
            {
                const auto s = steadiest (b, rd->sampleRate, 1.2);
                juce::AudioBuffer<float> x (b.getNumChannels(), s.len);
                for (int ch = 0; ch < b.getNumChannels(); ++ch) x.copyFrom (ch, 0, b, ch, s.from, s.len);
                b = x;
            }
            else dropLeadIn (b, rd->sampleRate, mode == "phrase");
            recorded = b.getNumSamples() / rd->sampleRate;
            if (const float top = b.getMagnitude (0, b.getNumSamples()); top > 0) b.applyGain (0.9f / top);     // quiet recordings use the full range
            p.setParamValue ("smpRoot", 60); p.setParamValue ("smpFine", 0);
            p.loadSamplerBuffer (b, rd->sampleRate, meta.name, {});
            p.setParamValue ("smpOn", 1); p.setParamValue ("synthOn", 0); p.setParamValue ("bassOn", 0);
            level = "smpLevel";
            // a phrase or chord is mapped by the key it is written in, a single note by its measured pitch
            int root = (int) p.getParamValue ("smpRoot");
            if (pc >= 0 && (mode != "shot" || root % 12 != pc)) { root = nearestTo (60, pc); p.setParamValue ("smpFine", 0); }
            p.setParamValue ("smpRoot", (float) root); meta.note = root;
            p.setParamValue ("smpStart", 0); p.setParamValue ("smpEnd", 1); p.setParamValue ("smpS", 1);
            if (mode == "phrase") { p.setParamValue ("smpLoop", 1); p.setParamValue ("smpLoopStart", 0); p.setParamValue ("smpLoopEnd", 1); p.setParamValue ("smpA", 0.003f); p.setParamValue ("smpR", 0.35f); meta.hold = 4.0f; }
            else if (mode == "shot") { p.setParamValue ("smpA", 0.001f); p.setParamValue ("smpR", 0.6f); meta.hold = (float) juce::jlimit (0.3, 3.0, b.getNumSamples() / rd->sampleRate); }
            else
            {
                const std::pair<const char*, float> v[] = { { "smpMode", 1.0f }, { "grainPos", 0.5f }, { "grainScan", 0.0f }, { "grainSize", 380.0f }, { "grainDensity", 18.0f }, { "grainSpray", 0.9f },
                                                            { "grainPitch", 0.04f }, { "grainWidth", 0.55f }, { "smpA", 0.35f }, { "smpR", 1.4f }, { "reverbMix", 0.22f } };
                for (auto& [id, x] : v) p.setParamValue (id, x);
                meta.hold = 2.5f;
            }
        }
        libcheck::Measure m {};
        for (int k = 0; k < 3; ++k)
        {
            m = libcheck::measure (p, meta.note, mode == "phrase" ? (float) recorded : meta.hold, sr);     // a phrase may have its loudest moment late
            if (! m.finite || k == 2) break;
            const float g = std::min (loud - m.loud, peak - std::max (m.peak, m.holdPeak));
            p.setParamValue (level, juce::jlimit (-40.0f, mode == "synth" ? 18.0f : 6.0f, p.getParamValue (level) + g));
        }
        if (! m.finite) { std::cerr << meta.name << ": not finite\n"; continue; }
        meta.brightness = std::round (m.centroid); meta.length = m.length;
        out.getChildFile (meta.category.replaceCharacter ('&', '+')).createDirectory();
        p.saveUserPreset (out.getChildFile (meta.category.replaceCharacter ('&', '+')).getChildFile (juce::File::createLegalFileName (meta.name) + ".efpreset"), &meta);
        std::cout << meta.name << "\t" << mode << "\t" << meta.category << "\t" << score << "\t" << meta.note << "\t" << m.loud << "\t" << std::max (m.peak, m.holdPeak) << "\t" << m.length << "\t" << m.centroid << std::endl;
    }
}
} // namespace bank
