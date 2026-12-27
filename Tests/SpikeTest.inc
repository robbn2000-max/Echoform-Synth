#include <random>
#include <deque>
#include <map>
// ECHOFORM_SPIKES=1: findet Blöcke, die ein Vielfaches der normalen Rechenzeit brauchen
// (in einer DAW = Knackser/Aussetzer). Treibt den Prozessor direkt mit zufälligen Noten und
// Parametersprüngen und ordnet jede Spitze den Parametern zu, die kurz davor geändert wurden.
#include <ctime>
#if JUCE_WINDOWS
static double spikeCpu() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }      // no thread clock here
#else
static double spikeCpu() { timespec ts {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec + ts.tv_nsec * 1.0e-9; }
#endif

static void spikeTest()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = juce::jlimit (22050.0, 192000.0, juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKESR", "48000").getDoubleValue());
    const int bs = juce::jlimit (16, 4096, juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKEBS", "256").getIntValue());
    const double budget = bs / sr;
    const int blocks = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKEBLOCKS", "60000").getIntValue();
    EchoformProcessor p;
    p.setPlayConfigDetails (0, 2, sr, bs);
    p.prepareToPlay (sr, bs);
    const bool worstCase = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKES", {}) == "worst";
    if (worstCase)
    {
        auto s = sweep::testSample(); p.loadSamplerBuffer (s, 48000, "Spike", {});
        for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "synthOn", 1 }, { "smpOn", 1 }, { "bassOn", 1 }, { "kickOn", 1 }, { "uniVoices", 7 },
                 { "smpMode", 1 }, { "chorusMix", 0.5f }, { "delayMix", 0.4f }, { "reverbMix", 0.5f }, { "bassMode", 2 }, { "ampR", 2.0f }, { "smpR", 2.0f } })
            p.setParamValue (k, v);
        // ECHOFORM_SPIKEOFF=synthOn,smpOn,...: switch single modules off to see where the time goes
        for (auto& id : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SPIKEOFF", {}), ",", {}))
            p.setParamValue (id, 0);
    }
    std::mt19937 r (7);
    auto rnd = [&] { return std::uniform_real_distribution<float> (0, 1) (r); };
    std::vector<const ParamDef*> defs; for (auto& d : paramDefs()) defs.push_back (&d);
    std::map<juce::String, int> seen, inSpike; std::map<juce::String, double> worst;
    std::deque<std::vector<juce::String>> recent;
    juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m;
    std::vector<std::pair<int, int>> held;
    std::vector<double> times;
    int spikes = 0;
    for (int k = 0; k < blocks; ++k)
    {
        std::vector<juce::String> changed;
        if (! worstCase && rnd() < 0.3f)
        {
            auto* d = defs[(size_t) (rnd() * defs.size()) % defs.size()];
            if (juce::String (d->id) != "master")
            {
                float v = d->min + rnd() * (d->max - d->min);
                if (d->type != PType::Float) v = std::round (v);
                p.setParamValue (d->id, v); changed.push_back (d->id); ++seen[d->id];
            }
        }
        recent.push_back (changed); if (recent.size() > 3) recent.pop_front();
        m.clear();
        for (auto it = held.begin(); it != held.end();) if (--it->second <= 0) { m.addEvent (juce::MidiMessage::noteOff (1, it->first), 0); it = held.erase (it); } else ++it;
        if (rnd() < 0.003f) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, rnd() < 0.5f ? 127 : 0), 0);
        if (rnd() < 0.03f) m.addEvent (juce::MidiMessage::pitchWheel (1, (int) (rnd() * 16383)), (int) (rnd() * (bs - 1)));
        if (rnd() < 0.03f) m.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (rnd() * 127)), (int) (rnd() * (bs - 1)));
        if (rnd() < 0.003f) m.addEvent (juce::MidiMessage::channelPressureChange (1, (int) (rnd() * 127)), 0);
        if (rnd() < (worstCase ? 0.2f : 0.03f) && held.size() < 16) { const int n = 24 + (int) (rnd() * 72); m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) (20 + rnd() * 107)), (int) (rnd() * (bs - 1))); held.push_back (std::make_pair (n, 2 + (int) (rnd() * 300))); }
        b.clear();
        const double c0 = spikeCpu();
        p.processBlock (b, m);
        const double t = spikeCpu() - c0;
        times.push_back (t);
        if (t > budget * 0.5)
        {
            ++spikes;
            std::set<juce::String> ids; for (auto& v : recent) for (auto& id : v) ids.insert (id);
            if (ids.empty()) ids.insert ("(keine Änderung)");
            for (auto& id : ids) { ++inSpike[id]; worst[id] = juce::jmax (worst[id], t / budget); }
        }
    }
    std::sort (times.begin(), times.end());
    std::cout << "[Spitzen] " << blocks << " Blöcke à " << bs << " @ " << sr << " Hz; Median " << times[times.size() / 2] / budget * 100 << " %, 99.9 % " << times[times.size() * 999 / 1000] / budget * 100
              << " %, max " << times.back() / budget * 100 << " % der Blockzeit; Blöcke > 50 %: " << spikes << "\n";
    std::vector<std::pair<juce::String, int>> v (inSpike.begin(), inSpike.end());
    std::sort (v.begin(), v.end(), [] (auto& a, auto& c) { return a.second > c.second; });
    for (size_t i = 0; i < v.size() && i < 30; ++i)
        std::cout << "  " << v[i].first << ": " << v[i].second << " von " << seen[v[i].first] << " Änderungen, max " << worst[v[i].first] * 100 << " %\n";
}

// ECHOFORM_TAILSTATE=<state-Datei>: lädt einen gespeicherten State, spielt eine Note mit
// Sustain, lässt los und misst, ob und welches Modul nach dem Loslassen weiterklingt.
static void tailStateTest (const juce::File& f)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::MemoryBlock mb; f.loadFileAsData (mb);
    // state saved through a VST3 host: unwrap the IComponent blob
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()); xml != nullptr && xml->hasTagName ("VST3PluginState"))
        if (auto* c = xml->getChildByName ("IComponent")) { juce::MemoryBlock inner; inner.fromBase64Encoding (c->getAllSubText()); mb = inner; }
    for (int variant = 0; variant < 5; ++variant)
    {
        EchoformProcessor p;
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        const char* names[] = { "alles", "nur Synth", "nur Bass", "nur Sampler", "ohne FX" };
        if (variant == 1) { p.setParamValue ("bassOn", 0); p.setParamValue ("smpOn", 0); }
        if (variant == 2) { p.setParamValue ("synthOn", 0); p.setParamValue ("smpOn", 0); }
        if (variant == 3) { p.setParamValue ("synthOn", 0); p.setParamValue ("bassOn", 0); }
        if (variant == 4) { p.setParamValue ("delayMix", 0); p.setParamValue ("reverbMix", 0); p.setParamValue ("chorusMix", 0); }
        p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        std::cout << names[variant] << ":";
        for (int s = 0; s < 26; ++s)
        {
            double sq = 0; int n = 0;
            for (int k = 0; k < 94; ++k)
            {
                m.clear(); b.clear();
                if (s == 0 && k == 0) { for (int nn : { 36, 48, 60, 67 }) m.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) 100), 0); }
                if (s == 1 && k == 0) for (int ch = 1; ch <= 16; ++ch) { m.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 0), 0); m.addEvent (juce::MidiMessage::allNotesOff (ch), 0); }
                p.processBlock (b, m);
                for (int i = 0; i < 512; ++i) { sq += b.getSample (0, i) * b.getSample (0, i); ++n; }
            }
            std::cout << " " << juce::roundToInt (10 * std::log10 (sq / n + 1e-14));
        }
        std::cout << " dBFS\n";
        if (variant == 0)
            for (auto& d : paramDefs()) std::cout << "   " << d.id << "=" << p.getParamValue (d.id) << (&d == &paramDefs().back() ? "\n" : "");
    }
}

// Note-off kommt an, auch wenn der MIDI-Kanal des Moduls umgestellt wurde, während die Note klang
static void testChannelSwitchNoteOff()
{
    std::cout << "[MIDI] Kanalwechsel bei gehaltener Note\n";
    for (int module = 0; module < 2; ++module)
    {
        EchoformProcessor p;
        if (module == 1) { auto s = sweep::testSample(); p.loadSamplerBuffer (s, 48000, "Gate", {}); }
        const char* chanId = module == 0 ? "bassChan" : "smpChan";
        for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "synthOn", 0 }, { "bassOn", module == 0 ? 1.0f : 0.0f }, { "smpOn", module == 1 ? 1.0f : 0.0f },
                 { "kickOn", 0 }, { "bassS", 1 }, { "smpS", 1 }, { "smpLoop", 1 }, { "reverbMix", 0 }, { "delayMix", 0 }, { chanId, 1 } })
            p.setParamValue (k, v);
        p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        double tail = 0;
        for (int k = 0; k < 400; ++k)
        {
            m.clear(); b.clear();
            if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
            if (k == 40) p.setParamValue (chanId, 7);
            if (k == 60) m.addEvent (juce::MidiMessage::noteOff (1, 48), 0);
            p.processBlock (b, m);
            if (k > 360) tail = std::max (tail, (double) b.getMagnitude (0, 512));
        }
        CHECK (tail < 1.0e-4, juce::String (module == 0 ? "Bass" : "Sampler") + ": Note endet nach Kanalwechsel (Rest " + juce::String (tail, 6) + ")");
    }
}

// Kurze Note bei "Bass-Einsatz nach Kick" > 0: die Taste wird losgelassen, bevor der Bass einsetzt. Die Note muss trotzdem enden
// (vorher klang der Bass endlos weiter, auch "Alle Noten aus" half nicht).
static void testBassOffsetShortNote()
{
    std::cout << "[MIDI] Kurze Note mit Bass-Versatz\n";
    for (int offset : { 12, 82, 120 })
        for (int lenSamples : { 1, 200, 3000, 6000 })
        {
            EchoformProcessor p;
            for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "synthOn", 0 }, { "bassOn", 1 }, { "kickOn", 1 }, { "bassOffset", (float) offset },
                     { "bassS", 1 }, { "bassR", 0.2f }, { "reverbMix", 0 }, { "delayMix", 0 } })
                p.setParamValue (k, v);
            p.setPlayConfigDetails (0, 2, 48000, 64); p.prepareToPlay (48000, 64);
            juce::AudioBuffer<float> b (2, 64); juce::MidiBuffer m;
            double tail = 0, body = 0;
            for (int k = 0; k < 3000; ++k)      // 4 s
            {
                m.clear(); b.clear();
                const int on = 0, off = lenSamples;
                if (on / 64 == k) m.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), on % 64);
                if (off / 64 == k) m.addEvent (juce::MidiMessage::noteOff (1, 36), off % 64);
                p.processBlock (b, m);
                if (k < 300) body = std::max (body, (double) b.getMagnitude (0, 64));
                if (k > 2700) tail = std::max (tail, (double) b.getMagnitude (0, 64));
            }
            CHECK (tail < 1.0e-4, "Bass-Versatz " + juce::String (offset) + " ms, Note " + juce::String (lenSamples) + " Samples: Note endet (Rest " + juce::String (tail, 6) + ")");
            CHECK (body > 1.0e-3, "Bass-Versatz " + juce::String (offset) + " ms, Note " + juce::String (lenSamples) + " Samples: Note ist hörbar");
        }
}

// ECHOFORM_PRESETAUDIT=<dir>: jeder Werks-Sound (Synth- und Bass-Presets) wird auf drei Tönen gespielt und vermessen:
// Lautheit, Spitze/Clipper, Gleichanteil, Knacks beim Anschlag und Loslassen, Ausklang, Anteil über 16 kHz.
// Mit Verzeichnis werden die Renderings als WAV abgelegt.
static void presetAudit (const juce::File& dir)
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; const int bs = 256;
    struct Row { juce::String name; double lufs, peak, dc, clickOn, clickOff, tail, hf; int clipped; };
    std::vector<Row> rows;
    auto run = [&] (const juce::String& name, const std::vector<std::pair<const char*, float>>& values, bool bass)
    {
        EchoformProcessor p;
        if (bass) { p.setParamValue ("synthOn", 0); p.setParamValue ("bassOn", 1); }
        for (auto& [k, v] : values) p.setParamValue (k, v);
        p.setPlayConfigDetails (0, 2, sr, bs); p.prepareToPlay (sr, bs);
        const std::vector<int> notes = bass ? std::vector<int> { 24, 36, 48 } : std::vector<int> { 36, 60, 84 };
        const int hold = (int) (1.2 * sr), len = (int) (4.0 * sr);
        juce::AudioBuffer<float> all (2, len * (int) notes.size()); all.clear();
        Row r { name, -140, 0, 0, 0, 0, -140, 0, 0 };
        double sumSq = 0; long cnt = 0; double hfE = 0, totE = 0;
        for (size_t ni = 0; ni < notes.size(); ++ni)
        {
            juce::AudioBuffer<float> b (2, bs); juce::MidiBuffer m;
            for (int pos = 0; pos < len; pos += bs)
            {
                m.clear(); b.clear();
                if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, notes[ni], (juce::uint8) 100), 0);
                if (pos <= hold && hold < pos + bs) m.addEvent (juce::MidiMessage::noteOff (1, notes[ni]), hold - pos);
                p.processBlock (b, m);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, (int) ni * len + pos, b, c, 0, std::min (bs, len - pos));
            }
            const float* L = all.getReadPointer (0, (int) ni * len); const float* R = all.getReadPointer (1, (int) ni * len);
            double dc = 0; float prevHp = 0, prevX = 0;
            for (int i = 0; i < len; ++i)
            {
                const float x = 0.5f * (L[i] + R[i]);
                r.peak = std::max (r.peak, (double) std::max (std::abs (L[i]), std::abs (R[i])));
                if (std::abs (L[i]) > 0.9f || std::abs (R[i]) > 0.9f) ++r.clipped;
                if (i < hold) { sumSq += x * x; ++cnt; dc += x; }
                // crude 16 kHz high-pass energy (first-order difference twice)
                const float hp = x - prevX; const float hp2 = hp - prevHp; prevX = x; prevHp = hp;
                if (i < hold) { hfE += hp2 * hp2; totE += x * x; }
            }
            if (ni == notes.size() - 1) r.dc = std::abs (dc / hold);   // low notes leave part of a period in the window
            // momentary loudness (ITU BS.1770 K-weighting, 400 ms windows), loudest window counts
            {
                struct Bq { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
                double ms = 0; std::vector<double> e ((size_t) len);
                for (int c = 0; c < 2; ++c)
                {
                    Bq s1 { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
                    Bq s2 { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
                    const float* X = c == 0 ? L : R;
                    for (int i = 0; i < len; ++i) { const double y = s2.run (s1.run (X[i])); e[(size_t) i] += y * y; }
                }
                const int w = (int) (0.4 * sr); double acc = 0;
                for (int i = 0; i < len; ++i) { acc += e[(size_t) i]; if (i >= w) acc -= e[(size_t) (i - w)]; if (i >= w - 1) ms = std::max (ms, acc / w); }
                r.lufs = std::max (r.lufs, -0.691 + 10 * std::log10 (ms + 1e-14));
            }
            // clicks: biggest sample step in the first 3 ms and around note-off vs the typical step of the held part
            auto stepMax = [&] (int a, int b2) { double mx = 0; for (int i = std::max (1, a); i < b2; ++i) mx = std::max (mx, (double) std::abs (L[i] - L[i - 1])); return mx; };
            // note-off click: biggest step right after release vs the steps just before it
            const double before = stepMax ((int) (0.3 * sr), hold) + 1e-6;   // biggest step anywhere in the held part
            r.clickOff = std::max (r.clickOff, stepMax (hold, hold + (int) (0.01 * sr)) / before);
            // note-on click: a jump at sample 0..2 that is large compared with the loudest later step
            r.clickOn = std::max (r.clickOn, stepMax (1, 3) / (stepMax (3, hold) + 1e-6));
            double tailSq = 0; for (int i = len - (int) (0.5 * sr); i < len; ++i) tailSq += L[i] * L[i];
            r.tail = std::max (r.tail, 10 * std::log10 (tailSq / (0.5 * sr) + 1e-14));
        }
        juce::ignoreUnused (sumSq, cnt);
        r.hf = totE > 0 ? 10 * std::log10 (hfE / totE + 1e-14) : -140;
        rows.push_back (r);
        if (dir != juce::File())
        {
            dir.createDirectory();
            juce::WavAudioFormat wav;
            auto f = dir.getChildFile (juce::File::createLegalFileName (name) + ".wav");
            f.deleteFile();
            if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream()))
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples()); }
        }
    };
    for (auto& pr : factoryPresets()) run (juce::String::fromUTF8 (pr.name), pr.values, false);
    for (auto& pr : bassPresets()) run ("Bass " + juce::String::fromUTF8 (pr.name), pr.values, true);
    std::vector<double> l; for (auto& r : rows) l.push_back (r.lufs);
    std::sort (l.begin(), l.end()); const double med = l[l.size() / 2];
    std::cout << "[Sounds] " << rows.size() << " Werks-Sounds, Median-Lautheit " << juce::String (med, 1) << " LUFS (momentan, max)\n";
    std::cout << "  Name                         LUFS   Spitze Clip   DC     KnackAn KnackAus Ausklang HF\n";
    for (auto& r : rows)
    {
        juce::StringArray warn;
        if (std::abs (r.lufs - med) > 4) warn.add ("Pegel");
        if (r.clipped > 0) warn.add ("Clipper");
        if (r.dc > 0.01) warn.add ("DC");
        if (r.clickOn > 1.5) warn.add ("Knacks-An");
        if (r.clickOff > 1.2) warn.add ("Knacks-Aus");
        if (r.tail > -70) warn.add ("klingt-weiter");
        std::printf ("  %-28s %6.1f %6.2f %5d %6.4f %7.1f %8.1f %8.1f %6.1f %s\n", r.name.toRawUTF8(), r.lufs, r.peak, r.clipped, r.dc, r.clickOn, r.clickOff, r.tail, r.hf,
                     warn.joinIntoString (",").toRawUTF8());
    }
}
