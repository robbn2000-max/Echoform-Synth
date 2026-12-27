#include <random>
#include <deque>
#include <map>
// ECHOFORM_SPIKES=1: findet Blöcke, die ein Vielfaches der normalen Rechenzeit brauchen
// (in einer DAW = Knackser/Aussetzer). Treibt den Prozessor direkt mit zufälligen Noten und
// Parametersprüngen und ordnet jede Spitze den Parametern zu, die kurz davor geändert wurden.
#include <ctime>
static double spikeCpu() { timespec ts {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec + ts.tv_nsec * 1.0e-9; }

static void spikeTest()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = 48000; const int bs = 256; const double budget = bs / sr;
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
