// ECHOFORM_ZIPPER=1: Stufen/Knistern bei Automation. Jeder stufenlose Parameter wird während
// einer gehaltenen Note über 1,5 s gleichmäßig verfahren (Wert pro 512er Block, wie ein Host).
// Gemessen wird die zweite Ableitung des Ausgangs an Blockgrenzen und am 16er-Steuerraster
// im Verhältnis zu den übrigen Samples, verglichen mit derselben Note ohne Automation.
namespace sweep
{
struct ZipStat { double block = 1, grid = 1; };

static ZipStat zipRender (Context c, const juce::String& id, bool ramp, float from, float to)
{
    EchoformProcessor p;
    if (c.sample) { auto s = testSample(); p.loadSamplerBuffer (s, kSr, "Zip", {}); }
    for (auto& [k, v] : c.values) p.setParamValue (k, v);
    p.setPlayConfigDetails (0, 2, kSr, kBlock); p.prepareToPlay (kSr, kBlock);
    auto* prm = p.apvts.getParameter (id);
    const int blocks = (int) (2.0 * kSr / kBlock);
    juce::AudioBuffer<float> b (2, kBlock); juce::MidiBuffer m;
    std::vector<float> out; out.reserve ((size_t) (blocks * kBlock));
    // another key (ECHOFORM_ZIPNOTE) tells real steps from a waveform that happens to lie in step with the blocks
    const int forced = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ZIPNOTE", "0").getIntValue();
    const int note = forced > 0 ? forced : (c.events.empty() ? 48 : c.events[0].second.getNoteNumber());
    for (int k = 0; k < blocks; ++k)
    {
        const float t = juce::jlimit (0.0f, 1.0f, (float) (k * kBlock / kSr - 0.3) / 1.5f);
        prm->setValueNotifyingHost (ramp ? from + (to - from) * t : 0.5f * (from + to));
        m.clear(); b.clear();
        if (k == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
        p.processBlock (b, m);
        for (int i = 0; i < kBlock; ++i) out.push_back (b.getSample (0, i));
    }
    // medians, so the rare big edges of saw waves that happen to land on a boundary do not count
    std::vector<double> vb, vg, vo;
    for (size_t i = (size_t) (0.3 * kSr); i < (size_t) (1.8 * kSr); ++i)
    {
        const double d2 = std::abs (out[i] - 2 * out[i - 1] + out[i - 2]);
        if (i % kBlock <= 1) vb.push_back (d2);
        else if (i % 16 <= 1) vg.push_back (d2);
        else vo.push_back (d2);
    }
    auto med = [] (std::vector<double>& v) { if (v.empty()) return 0.0; std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end()); return v[v.size() / 2]; };
    const double base = med (vo) + 1e-9;
    return { med (vb) / base, med (vg) / base };
}

static void zipperTest()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::cout << "[Stufen] Automation jedes stufenlosen Parameters (Faktor > 1.3 = hörbare Stufen)\n";
    const auto only = juce::SystemStats::getEnvironmentVariable ("ECHOFORM_ZIPPER", "1");
    int bad = 0;
    for (auto& d : paramDefs())
    {
        if (d.type != PType::Float) continue;
        const juce::String id (d.id), g (d.group);
        if (only != "1" && ! g.startsWith (only) && only != id) continue;
        Context c = contextFor (id);
        c.values["ampS"] = 1; c.values["smpS"] = 1; c.values["smpLoop"] = 1; c.values["bassS"] = 1; c.values["bassDecay"] = 3;
        if (g == "fx" || g == "sc") { c.values["delayMix"] = id.startsWith ("delay") ? 0.5f : 0.0f; c.values["reverbMix"] = id.startsWith ("reverb") ? 0.4f : 0.0f; c.values["chorusMix"] = id.startsWith ("chorus") ? 0.5f : 0.0f; }
        const auto stat = zipRender (c, id, false, 0.25f, 0.75f);
        const auto mov  = zipRender (c, id, true,  0.25f, 0.75f);
        const double fb = mov.block / stat.block, fg = mov.grid / stat.grid;
        const bool flag = fb > 1.3 || fg > 1.3;
        bad += flag ? 1 : 0;
        if (flag || only != "1")
            std::cout << "  " << (flag ? "STUFEN " : "ok     ") << id << " (" << g << "): Blockgrenze x" << juce::String (fb, 2) << ", 16er-Raster x" << juce::String (fg, 2) << "\n";
    }
    std::cout << "  " << bad << " Parameter mit Stufen\n";
}
}
