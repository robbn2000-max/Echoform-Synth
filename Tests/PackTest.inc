// Pack test: analyse, recreate and key-map every audio file of a sample folder.
// ECHOFORM_PACKTEST=<dir>  [ECHOFORM_PACKQ=0|1|2]  [ECHOFORM_PACKMATCH=0 -> analysis + mapping only]
// [ECHOFORM_PACKOUT=<dir> -> writes original/recreation WAV pairs]
#include <fstream>

static int labelPitchClass (const juce::String& name)
{
    // key at the end of the name, e.g. "HHT_808_04_oneshot_E", "..._C#", "808_C#_one_shot"
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    auto toks = juce::StringArray::fromTokens (name.replaceCharacters ("- ()", "____"), "_", "");
    for (int i = toks.size(); --i >= 0;)
    {
        auto t = toks[i].trim();
        juce::String base = t.upToFirstOccurrenceOf ("m", false, false);   // allow "Am" style
        if (t.endsWithIgnoreCase ("min")) base = t.dropLastCharacters (3);
        base = base.replace ("b", "-flat");
        for (int k = 0; k < 12; ++k)
        {
            if (base == names[k]) return k;
            if (base == juce::String (names[(k + 1) % 12]).substring (0, 1) + "-flat" && juce::String (names[(k + 1) % 12]).length() == 1) return k;
        }
    }
    return -1;
}

static float centsBetween (float f, float ref) { return 1200.0f * std::log2 (std::max (1e-3f, f) / std::max (1e-3f, ref)); }
static float noteHz (int note) { return 440.0f * std::pow (2.0f, (note - 69) / 12.0f); }

// play one note through the full processor and measure the pitch that comes out
static float playAndMeasure (EchoformProcessor& p, int note, double sr, std::vector<float>* keep = nullptr,
                             double holdSecs = 1.2, double totalSecs = 1.6, juce::AudioBuffer<float>* keepStereo = nullptr)
{
    const int block = 512, total = (int) (sr * totalSecs), hold = (int) (sr * holdSecs);
    juce::AudioBuffer<float> b (2, block);
    std::vector<float> mono; mono.reserve ((size_t) total);
    if (keepStereo) keepStereo->setSize (2, ((total + block - 1) / block) * block);
    juce::MidiBuffer midi;
    // the note before may have a release of many seconds: measure this one on its own, not mixed with its tail
    p.prepareToPlay (sr, block);
    for (int i = 0; i < 40; ++i) { midi.clear(); if (i == 0) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0); b.clear(); p.processBlock (b, midi); }
    for (int pos = 0; pos < total; pos += block)
    {
        midi.clear(); b.clear();
        if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
        if (pos <= hold && pos + block > hold) midi.addEvent (juce::MidiMessage::noteOff (1, note), hold - pos);
        p.processBlock (b, midi);
        for (int i = 0; i < block; ++i) mono.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i)));
        if (keepStereo) for (int c = 0; c < 2; ++c) keepStereo->copyFrom (c, pos, b, c, 0, block);
    }
    if (keep) *keep = mono;
    juce::AudioBuffer<float> mb (1, (int) mono.size()); mb.copyFrom (0, 0, mono.data(), (int) mono.size());
    auto m = prepareMono (mb, sr, 3.0);
    if (m.empty()) return 0;
    auto a = analyseSound (m, sr);
    return a.pitched ? a.f0 : 0.0f;
}

// play a transcribed melody through the processor
static std::vector<float> renderNotes (EchoformProcessor& p, const std::vector<ef::NoteEvent>& notes, double sr, double totalSecs)
{
    const int block = 256, total = (int) (sr * totalSecs);
    juce::AudioBuffer<float> b (2, block);
    juce::MidiBuffer midi;
    for (int i = 0; i < 40; ++i) { midi.clear(); if (i == 0) midi.addEvent (juce::MidiMessage::allNotesOff (1), 0); b.clear(); p.processBlock (b, midi); }
    std::vector<float> mono; mono.reserve ((size_t) total);
    for (int pos = 0; pos < total; pos += block)
    {
        midi.clear(); b.clear();
        for (auto& n : notes)
        {
            if (n.midi < 0) continue;
            const int on = (int) (n.start * sr), off = (int) (n.end * sr);
            if (off >= pos && off < pos + block) midi.addEvent (juce::MidiMessage::noteOff (1, n.midi), off - pos);
            if (on >= pos && on < pos + block) midi.addEvent (juce::MidiMessage::noteOn (1, n.midi, n.velocity), on - pos);
        }
        p.processBlock (b, midi);
        for (int i = 0; i < block; ++i) mono.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i)));
    }
    mono.resize ((size_t) total);
    return mono;
}

static void writeWavStereo (const juce::File& f, const juce::AudioBuffer<float>& x, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (! os) return;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
    if (! w) return;
    os.release();
    juce::AudioBuffer<float> y (x);
    const float pk = y.getMagnitude (0, y.getNumSamples());
    if (pk > 0 && juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKRAW", {}).isEmpty()) y.applyGain (0.8f / pk);
    w->writeFromAudioSampleBuffer (y, 0, y.getNumSamples());
}

static void writeWav (const juce::File& f, const std::vector<float>& x, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (! os) return;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 24, {}, 0));
    if (! w) return;
    os.release();
    float pk = 0; for (auto v : x) pk = std::max (pk, std::abs (v));
    std::vector<float> y (x); if (pk > 0) for (auto& v : y) v *= 0.8f / pk;
    const float* ch[] = { y.data() };
    w->writeFromFloatArrays (ch, 1, (int) y.size());
}

static void packTest (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init;
    const int quality = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKQ", "1").getIntValue();
    const bool doMatch = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKMATCH", "1") != "0";
    const juce::File outDir (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKOUT", {}));
    if (outDir != juce::File()) outDir.createDirectory();
    const juce::File presetDir (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PRESETOUT", {}));
    if (presetDir != juce::File()) presetDir.createDirectory();
    juce::Array<juce::File> files;
    for (auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
    {
        auto f = e.getFile();
        if (f.getFileName().startsWith ("._") || f.getFileName().startsWith (".")) continue;
        auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3" || ext.isEmpty()) files.add (f);
    }
    struct Cmp { int compareElements (const juce::File& a, const juce::File& b) const { return a.getFullPathName().compareNatural (b.getFullPathName()); } } cmp;
    files.sort (cmp);
    const double sr = 44100.0;
    std::cout << "file\tdur\tpitched\tconf\tf0\tnote\tcents\tlabel\tlabelOK\tscore\tsynthRoot_ct\tsynth+7_ct\tsynth-12_ct\tsynth+12_ct\tsmpRoot_ct\tsmp+5_ct\tsmp-12_ct\tsecs\tfullScore\tloopNotes\tloopScore\tside_ref/out\n";
    for (auto& f : files)
    {
        EchoformProcessor p;
        p.setPlayConfigDetails (0, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        juce::String err;
        if (! p.importReference (f, err)) { std::cout << f.getFileName() << "\tERR " << err << "\n"; continue; }
        // relative name for the report
        auto rel = f.getRelativePathFrom (dir);
        const auto& a = p.getReferenceAnalysis();
        const int label = labelPitchClass (f.getFileNameWithoutExtension());
        const bool isLoop = p.referenceIsLoop();
        int loopScore = -1;
        juce::String widthInfo = "-";
        if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_NOTES", {}).isNotEmpty())
        {
            std::cerr << "== " << rel << (isLoop ? "  LOOP" : "") << "\n";
            for (auto& n : p.getReferenceNotes()) std::cerr << "  " << juce::String (n.start, 2) << "-" << juce::String (n.end, 2) << " " << (n.midi >= 0 ? juce::MidiMessage::getMidiNoteName (n.midi, true, true, 3) : juce::String ("?")) << " v" << juce::String (n.velocity, 2) << "\n";
        }
        juce::String labelOk = label < 0 || isLoop ? "-" : (a.pitched && a.midiNote % 12 == label ? "OK" : "WRONG");
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        int score = -1, fullScore = -1;
        juce::String sRoot = "-", s7 = "-", sm12 = "-", s12 = "-", smRoot = "-", sm5 = "-", smm12 = "-";
        // all engines off except the one under test; no FX tails
        p.setParamValue ("smpOn", 0); p.setParamValue ("bassOn", 0);
        p.setParamValue ("reverbMix", 0); p.setParamValue ("delayMix", 0); p.setParamValue ("chorusMix", 0);
        if (doMatch)
        {
            p.startMatching (quality);
            while (p.getMatcher().running()) juce::Thread::sleep (20);
            auto res = p.getMatcher().results();
            if (! res.empty())
            {
                score = res[0].score;
                p.applyMatchResult (0);
                if (outDir != juce::File())
                {
                    std::vector<float> rendered;
                    juce::AudioBuffer<float> renderedSt;
                    playAndMeasure (p, a.pitched ? a.midiNote : 60, sr, &rendered, a.holdTime, a.duration + 0.05, &renderedSt);
                    float sideOut = 0, hs = 0; measureStereo (renderedSt, sr, sideOut, hs);
                    widthInfo = juce::String (p.getReferenceSide(), 2) + "/" + juce::String (sideOut, 2);
                    auto stem = rel.replaceCharacters ("/\\ ", "___").upToLastOccurrenceOf (".", false, false);
                    if (stem.isEmpty()) stem = rel.replaceCharacters ("/\\ ", "___");
                    writeWavStereo (outDir.getChildFile (stem + "_1_original.wav"), p.getReferenceStereo(), p.getReferenceRate());
                    writeWavStereo (outDir.getChildFile (stem + "_2_echoform.wav"), renderedSt, sr);
                    fullScore = compareSounds (p.getReferenceMono(), p.getReferenceRate(), rendered, sr);
                    if (isLoop)
                    {
                        // the whole loop: transcribed notes played with the recreated patch
                        const double secs = std::min (12.0, p.getReferenceLoop().size() / p.getReferenceRate());
                        auto loopOut = renderNotes (p, p.getReferenceNotes(), sr, secs);
                        std::vector<float> orig (p.getReferenceLoop().begin(), p.getReferenceLoop().begin() + (long) (secs * p.getReferenceRate()));
                        writeWav (outDir.getChildFile (stem + "_3_loop_original.wav"), orig, p.getReferenceRate());
                        writeWav (outDir.getChildFile (stem + "_4_loop_echoform.wav"), loopOut, sr);
                        loopScore = compareSounds (orig, p.getReferenceRate(), loopOut, sr, secs);
                    }
                }
                if (presetDir != juce::File())
                {
                    auto name = f.getFileNameWithoutExtension();
                    p.saveUserPreset (presetDir.getChildFile (juce::File::createLegalFileName (name) + ".efpreset"));
                    if (isLoop) p.exportReferenceMidi (presetDir.getChildFile (juce::File::createLegalFileName (name) + ".mid"));
                }
            }
        }
        if (a.pitched)
        {
            const int r = a.midiNote;
            auto meas = [&] (int note) { const float f0 = playAndMeasure (p, note, sr); return f0 > 0 ? juce::String (centsBetween (f0, noteHz (note)), 0) : juce::String ("unpitched"); };
            if (doMatch && score >= 0) { sRoot = meas (r); s7 = meas (r + 7); if (r - 12 >= 24) sm12 = meas (r - 12); s12 = meas (r + 12); }
            // sampler mapping
            p.setParamValue ("synthOn", 0);
            if (isLoop ? (p.referenceToSampler(), true) : p.loadSamplerFile (f, err))
            {
                p.setParamValue ("smpOn", 1);
                for (int i = 0; i < 4; ++i) { juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m; p.processBlock (b, m); } // swap in sample
                const int root = (int) p.getParamValue ("smpRoot");
                smRoot = meas (root); sm5 = meas (root + 5); if (root - 12 >= 24) smm12 = meas (root - 12);
            }
        }
        const auto secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        std::cout << rel << "\t" << juce::String (a.duration, 2) << "\t" << (a.pitched ? "yes" : "no") << "\t" << juce::String (a.pitchConfidence, 2)
                  << "\t" << juce::String (a.f0, 1) << "\t" << (a.pitched ? juce::MidiMessage::getMidiNoteName (a.midiNote, true, true, 3) : juce::String ("-"))
                  << "\t" << juce::String (a.cents, 0) << "\t" << (label >= 0 ? juce::MidiMessage::getMidiNoteName (label, true, false, 3) : juce::String ("-"))
                  << "\t" << labelOk << "\t" << score << "\t" << sRoot << "\t" << s7 << "\t" << sm12 << "\t" << s12
                  << "\t" << smRoot << "\t" << sm5 << "\t" << smm12 << "\t" << juce::String (secs, 1) << "\t" << fullScore << "\t" << (isLoop ? juce::String ((int) p.getReferenceNotes().size()) : juce::String ("-")) << "\t" << loopScore << "\t" << widthInfo << std::endl;
    }
}

static std::vector<float> readMono (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (! r) return {};
    sr = r->sampleRate;
    juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    std::vector<float> m ((size_t) b.getNumSamples(), 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] += b.getSample (c, i);
    return m;
}

// ECHOFORM_COMPARE=<dir with *_1_original.wav / *_2_echoform.wav pairs>
static void comparePairs (const juce::File& dir)
{
    juce::Array<juce::File> files = dir.findChildFiles (juce::File::findFiles, false, "*_1_original.wav");
    struct Cmp { int compareElements (const juce::File& a, const juce::File& b) const { return a.getFileName().compareNatural (b.getFileName()); } } cmp;
    files.sort (cmp);
    for (auto& f : files)
    {
        auto g = f.getSiblingFile (f.getFileName().replace ("_1_original.wav", "_2_echoform.wav"));
        double sa = 44100, sb = 44100;
        auto a = readMono (f, sa), b = readMono (g, sb);
        // the rendering starts with the note; trim leading silence of both like the importer does
        auto trim = [] (std::vector<float>& v) { float pk = 0; for (auto x : v) pk = std::max (pk, std::abs (x)); size_t i = 0; while (i < v.size() && std::abs (v[i]) < pk * 0.003f) ++i; i = i > 32 ? i - 32 : 0; v.erase (v.begin(), v.begin() + (long) i); };
        trim (a); trim (b);
        std::cout << f.getFileName().replace ("_1_original.wav", "") << "\t" << compareSounds (a, sa, b, sb) << "\n";
    }
}

// ECHOFORM_HOLDTEST=<dir>: recreate each sound, then hold the note for 8 s and report level,
// crest and high-band share over time (catches recreations that turn loud / distorted when held)
static void holdTest (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 44100.0;
    const juce::File outDir (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKOUT", {}));
    for (auto& e : juce::RangedDirectoryIterator (dir, true, "*.wav", juce::File::findFiles))
    {
        auto f = e.getFile();
        EchoformProcessor p;
        p.setPlayConfigDetails (0, 2, sr, 512);
        p.prepareToPlay (sr, 512);
        juce::String err;
        if (! p.importReference (f, err)) continue;
        p.setParamValue ("smpOn", 0); p.setParamValue ("bassOn", 0);
        p.startMatching (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_PACKQ", "1").getIntValue());
        while (p.getMatcher().running()) juce::Thread::sleep (20);
        p.applyMatchResult (0);
        const auto& a = p.getReferenceAnalysis();
        std::vector<float> mono; juce::AudioBuffer<float> st;
        playAndMeasure (p, a.pitched ? a.midiNote : 60, sr, &mono, 8.0, 8.5, &st);
        if (outDir != juce::File()) { outDir.createDirectory(); writeWavStereo (outDir.getChildFile (f.getFileNameWithoutExtension() + "_hold.wav"), st, sr); }
        std::cout << f.getFileName() << " (dur " << juce::String (a.duration, 2) << " s, sustain " << juce::String (p.getParamValue ("ampS"), 2)
                  << ", level " << juce::String (p.getParamValue ("synthLevel"), 1) << " dB)\n";
        juce::IIRFilter hp; hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 2000.0));
        std::vector<float> h (mono); hp.processSamples (h.data(), (int) h.size());
        for (double t = 0; t + 0.5 <= 8.5; t += 0.5)
        {
            const size_t a0 = (size_t) (t * sr), a1 = (size_t) ((t + 0.5) * sr);
            double e2 = 0, eh = 0; float pk = 0; int clip = 0;
            for (size_t i = a0; i < a1 && i < mono.size(); ++i) { e2 += mono[i] * mono[i]; eh += h[i] * h[i]; pk = std::max (pk, std::abs (mono[i])); if (std::abs (mono[i]) > 0.9f) ++clip; }
            const double rms = std::sqrt (e2 / (a1 - a0));
            std::cout << "  " << juce::String (t, 1) << "s rms " << juce::String (juce::Decibels::gainToDecibels ((float) rms), 1) << " dB peak "
                      << juce::String (juce::Decibels::gainToDecibels (pk), 1) << " hi " << juce::String (100.0 * eh / std::max (1e-12, e2), 1) << "% clip " << clip << "\n";
        }
    }
}
