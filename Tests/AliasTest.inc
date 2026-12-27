// ECHOFORM_ALIAS=1: aliasing of the synth oscillators. Each setting plays one high note through an open filter with
// drift, unison and effects off; the energy that does not sit on a harmonic of the note (folded-back partials) is
// below 18 kHz is reported relative to the whole signal. Clean digital oscillators stay below about -60 dB.
static double aliasRatioDb (EchoformProcessor& p, int note, double sr, double fundamentalDiv = 1.0)
{
    const int bs = 256, len = (int) (0.8 * sr);
    juce::AudioBuffer<float> all (1, len), b (2, bs); juce::MidiBuffer m;
    for (int pos = 0; pos < len; pos += bs)
    {
        m.clear(); b.clear();
        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
        p.processBlock (b, m);
        for (int i = 0; i < std::min (bs, len - pos); ++i) all.setSample (0, pos + i, 0.5f * (b.getSample (0, i) + b.getSample (1, i)));
    }
    m.clear(); m.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    for (int k = 0; k < 200; ++k) { b.clear(); p.processBlock (b, m); m.clear(); }
    constexpr int order = 14, N = 1 << order;
    juce::dsp::FFT fft (order); std::vector<float> d ((size_t) N * 2, 0.0f);
    const int start = len - N;
    for (int i = 0; i < N; ++i)   // 4-term Blackman-Harris: side lobes below -92 dB, so leakage is not counted as aliasing
    {
        const double x = juce::MathConstants<double>::twoPi * i / (N - 1);
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x);
        d[(size_t) i] = (float) (all.getSample (0, start + i) * w);
    }
    fft.performFrequencyOnlyForwardTransform (d.data());
    const double f0 = 440.0 * std::pow (2.0, (note - 69) / 12.0) / fundamentalDiv, binHz = sr / N;
    double harm = 0, rest = 0;
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ALIASDBG", {}).isNotEmpty())
    {
        std::vector<std::pair<float, int>> top; for (int k = 2; k < N / 2; ++k) top.push_back ({ d[(size_t) k], k });
        std::sort (top.rbegin(), top.rend());
        for (int i = 0; i < 16; ++i) std::cout << "      " << juce::String (top[(size_t) i].second * binHz, 1) << " Hz  " << juce::String (juce::Decibels::gainToDecibels (top[(size_t) i].first / top[0].first), 1) << " dB  h=" << juce::String (top[(size_t) i].second * binHz / f0, 3) << "\n";
    }
    for (int k = 2; k < N / 2; ++k)
    {
        const double f = k * binHz, pw = (double) d[(size_t) k] * d[(size_t) k];
        if (f < 30.0 || f > 18000.0) continue;   // only what can be heard; folded parts above 18 kHz are inaudible
        const double h = f / f0, dist = std::abs (h - std::round (h)) * f0;
        if (std::round (h) >= 1 && dist < 6 * binHz + f0 * 0.002) harm += pw; else rest += pw;
    }
    double full = 0; for (int k = 2; k < N / 2; ++k) full += (double) d[(size_t) k] * d[(size_t) k];
    juce::ignoreUnused (harm);
    // relative to the whole signal, so a sound whose partials all lie above hearing (8-fold sync on C7) is judged fairly
    return 10 * std::log10 ((rest + 1e-20) / (full + 1e-20));
}

static void aliasTest()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double sr = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ALIASSR", "48000").getDoubleValue();
    struct Case { juce::String name; std::vector<std::pair<const char*, float>> v; };
    std::vector<Case> cases;
    const char* shapes[] = { "Sinus", "Dreieck", "Saege", "Rechteck", "Puls" };
    for (int i = 0; i < 5; ++i) cases.push_back ({ juce::String ("Analog ") + shapes[i], { { "oscAType", 0 }, { "oscAWave", i / 4.0f } } });
    const char* tables[] = { "Klassik", "Obertoene", "Formant", "Pulsbreite", "Sync-Sweep", "FM-Glocke", "Digital", "Spektral" };
    for (int t = 0; t < 8; ++t) for (float pos : { 0.1f, 0.5f, 0.9f })
        cases.push_back ({ juce::String ("WT ") + tables[t] + " " + juce::String (pos, 1), { { "oscAType", 1 }, { "oscATable", (float) t }, { "oscAWave", pos } } });
    const char* warps[] = { "", "Sync", "Biegen+", "Biegen-", "Spiegeln", "Quantisieren" };
    for (int w = 1; w < 6; ++w) for (float amt : { 0.4f, 1.0f })
        cases.push_back ({ juce::String ("Warp ") + warps[w] + " " + juce::String (amt, 1), { { "oscAType", 1 }, { "oscATable", 0 }, { "oscAWave", 0.5f }, { "oscAWarpMode", (float) w }, { "oscAWarp", amt } } });
    for (float fm : { 0.3f, 0.7f, 1.0f })
        cases.push_back ({ "FM " + juce::String (fm, 1), { { "oscAType", 0 }, { "oscAWave", 0.0f }, { "fmAmount", fm }, { "oscBType", 0 }, { "oscBWave", 0.0f }, { "oscBSemi", 0 }, { "oscBFine", 0 } } });
    cases.push_back ({ "Sub-Oszillator", { { "oscAType", 0 }, { "oscAWave", 0.0f }, { "subLevel", 1.0f } } });
    cases.push_back ({ "Filter-Drive 1.0", { { "oscAType", 0 }, { "oscAWave", 0.5f }, { "fltDrive", 1.0f } } });

    std::cout << "[Aliasing] Anteil nicht-harmonischer Energie (dB) auf C5 / C6 / C7\n";
    double worst = -200; juce::String worstName;
    const auto only = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ALIASONLY", {});
    for (auto& c : cases)
    {
        if (only.isNotEmpty() && ! c.name.startsWith (only)) continue;
        juce::String line = "  " + c.name.paddedRight (' ', 26);
        double caseWorst = -200;
        for (int note : { 84, 96, 108 })
        {
            EchoformProcessor p;
            p.setPlayConfigDetails (0, 2, sr, 256); p.prepareToPlay (sr, 256);
            for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "oscMix", 0 }, { "drift", 0 }, { "uniVoices", 1 }, { "cutoff", 20000 }, { "reso", 0 },
                     { "fltEnv", 0 }, { "fltKey", 0 }, { "fltDrive", 0 }, { "ampA", 0.001f }, { "ampS", 1 }, { "chorusMix", 0 }, { "delayMix", 0 }, { "reverbMix", 0 },
                     { "fxWidth", 0 }, { "velSens", 0 }, { "lfoPitch", 0 }, { "fmAmount", 0 }, { "subLevel", 0 }, { "fltMode", 0 } })
                p.setParamValue (k, v);
            for (auto& [k, v] : c.v) p.setParamValue (k, v);
            const double r = aliasRatioDb (p, note, sr, c.name.startsWith ("Sub") ? 2.0 : 1.0);
            line << juce::String (r, 1).paddedLeft (' ', 8);
            caseWorst = std::max (caseWorst, r);
        }
        if (caseWorst > -45) line << "   << hoerbar";
        else if (caseWorst > -60) line << "   < leicht";
        std::cout << line << "\n";
        if (caseWorst > worst) { worst = caseWorst; worstName = c.name; }
    }
    std::cout << "  schlechtester Fall: " << worstName << " " << juce::String (worst, 1) << " dB\n";

    // Sampler: a bright band-limited saw (partials up to 20 kHz) recorded on A2, played transposed upwards
    {
        std::cout << "[Aliasing] Sampler, heller Saegezahn auf A2, gespielt auf A2 / +7 / +12 / +19 / +24 Halbtoene\n";
        juce::AudioBuffer<float> saw (2, (int) sr * 3);
        const double f = 110.0;
        for (int i = 0; i < saw.getNumSamples(); ++i)
        {
            double v = 0; for (int h = 1; h * f < 20000.0; ++h) v += std::sin (juce::MathConstants<double>::twoPi * f * h * i / sr) / h;
            saw.setSample (0, i, (float) (0.4 * v)); saw.setSample (1, i, (float) (0.4 * v));
        }
        for (int mode : { 0 })   // granular grains are windowed: their side bands are wanted, not aliasing
        {
            juce::String line = juce::String ("  ") + (mode == 0 ? "Klassisch" : "Granular ");
            line = line.paddedRight (' ', 28);
            for (int st : { 0, 7, 12, 19, 24 })
            {
                EchoformProcessor p;
                p.setPlayConfigDetails (0, 2, sr, 256); p.prepareToPlay (sr, 256);
                p.loadSamplerBuffer (saw, sr, "Saw", {});
                for (int w = 0; w < 400 && p.getSample() != nullptr && ! p.getSample()->mipsReady.load(); ++w) juce::Thread::sleep (5);   // built in the background
                for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "synthOn", 0 }, { "smpOn", 1 }, { "smpMode", (float) mode }, { "smpRoot", 45 },
                         { "smpTune", 0 }, { "smpFine", 0 }, { "smpLoop", 1 }, { "smpS", 1 }, { "smpCutoff", 20000 }, { "smpDrive", 0 }, { "smpCrush", 0 }, { "smpDownsample", 0 },
                         { "chorusMix", 0 }, { "delayMix", 0 }, { "reverbMix", 0 }, { "fxWidth", 0 }, { "grainSpray", 0 }, { "grainPitch", 0 }, { "grainWidth", 0 }, { "smpReso", 0 } })
                    p.setParamValue (k, v);
                const double r = aliasRatioDb (p, 45 + st, sr);
                line << juce::String (r, 1).paddedLeft (' ', 8);
            }
            std::cout << line << "\n";
        }
    }

    // Bass-Labor: body shapes and the four distortions on C1 / C2 / C3 / C4 (Reese is left out: its detuned saws are
    // meant to sit between the harmonics)
    std::cout << "[Aliasing] Bass-Labor auf C1 / C2 / C3 / C4\n";
    const char* dist[] = { "Warm", "Hart", "Fold", "Bitcrush" };
    std::vector<Case> bass;
    for (float shape : { 0.0f, 0.5f, 1.0f }) bass.push_back ({ "Form " + juce::String (shape, 1), { { "bassShape", shape }, { "bassDrive", 0.0f } } });
    for (int t = 0; t < 4; ++t) for (float dr : { 0.4f, 1.0f })
        bass.push_back ({ juce::String (dist[t]) + " " + juce::String (dr, 1), { { "bassShape", 0.5f }, { "bassDistType", (float) t }, { "bassDrive", dr } } });
    for (auto& c : bass)
    {
        if (only.isNotEmpty() && ! c.name.startsWith (only)) continue;
        juce::String line = "  " + c.name.paddedRight (' ', 26);
        double caseWorst = -200;
        for (int note : { 36, 48, 60, 72 })
        {
            EchoformProcessor p;
            p.setPlayConfigDetails (0, 2, sr, 256); p.prepareToPlay (sr, 256);
            for (auto& [k, v] : std::vector<std::pair<const char*, float>> { { "synthOn", 0 }, { "bassOn", 1 }, { "bassMode", 1 }, { "bassDrop", 0 }, { "bassS", 1 },
                     { "bassDecay", 10 }, { "bassCutoff", 20000 }, { "bassReso", 0 }, { "bassFltEnv", 0 }, { "bassGlide", 0 }, { "kickOn", 0 }, { "bassComp", 0 },
                     { "chorusMix", 0 }, { "delayMix", 0 }, { "reverbMix", 0 }, { "fxWidth", 0 }, { "bLfoAmt", 0 }, { "bsubOn", 0 } })
                p.setParamValue (k, v);
            for (auto& [k, v] : c.v) p.setParamValue (k, v);
            const double r = aliasRatioDb (p, note, sr);
            line << juce::String (r, 1).paddedLeft (' ', 8);
            caseWorst = std::max (caseWorst, r);
        }
        if (caseWorst > -45) line << "   << hoerbar";
        else if (caseWorst > -60) line << "   < leicht";
        std::cout << line << "\n";
    }
}
