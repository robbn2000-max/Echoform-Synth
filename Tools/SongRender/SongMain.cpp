// SongRender: plays a song (JSON) with one CELL per track, writes stems, a mix and one .vstpreset per track.
// Used for the demo beats and for comparing a Cubase export with what the plug-in should sound like.
//   SongRender song.json outDir [--block N]
#include "../../Source/PluginProcessor.h"
#include "../../Source/HostPresets.h"
#include <iostream>

using namespace ef;

struct Head : juce::AudioPlayHead
{
    double bpm = 120, sr = 48000; juce::int64 pos = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i; i.setBpm (bpm); i.setIsPlaying (true); i.setTimeInSamples (pos); i.setTimeInSeconds ((double) pos / sr); i.setPpqPosition ((double) pos / sr * bpm / 60.0);
        return i;
    }
};

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile(); juce::WavAudioFormat w;
    std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (new juce::FileOutputStream (f), sr, 2, 24, {}, 0));
    if (wr != nullptr) wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::cout << "SongRender song.json outDir [--block N]\n"; return 1; }
    juce::ScopedJuceInitialiser_GUI init;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const auto song = juce::JSON::parse (cwd.getChildFile (juce::String::fromUTF8 (argv[1])));
    const auto dir = cwd.getChildFile (juce::String::fromUTF8 (argv[2])); dir.createDirectory();
    int bs = 512; for (int i = 3; i + 1 < argc; ++i) if (juce::String (argv[i]) == "--block") bs = juce::String (argv[i + 1]).getIntValue();
    const double sr = 48000, bpm = song["tempo"], beats = song["beats"];
    const int total = (int) std::ceil (beats * 60.0 / bpm * sr);
    juce::SharedResourcePointer<PresetLibrary> lib;
    juce::AudioBuffer<float> mix (2, total); mix.clear();
    std::map<juce::String, juce::AudioBuffer<float>> stems;
    for (auto& t : *song["tracks"].getArray())
    {
        const auto name = t["name"].toString();
        EchoformProcessor p; p.setPlayConfigDetails (0, 2, sr, bs); p.setNonRealtime (true);
        if (auto want = t["preset"].toString(); want.isNotEmpty())
        {
            const PresetInfo* found = nullptr; for (auto& x : lib->all()) if (x.name == want) { found = &x; break; }
            if (found == nullptr) { std::cout << "Preset fehlt: " << want << "\n"; return 2; }
            p.loadLibraryPreset (*found);
        }
        if (auto s = t["sample"].toString(); s.isNotEmpty()) { juce::String e; if (! p.loadSamplerFile (cwd.getChildFile (s), e)) { std::cout << e << "\n"; return 2; } }
        if (auto* o = t["set"].getDynamicObject()) for (auto& kv : o->getProperties())
        {
            if (findDef (kv.name.toString()) == nullptr) { std::cout << "Parameter fehlt: " << kv.name.toString() << "\n"; return 2; }
            p.setParamValue (kv.name.toString(), (float) kv.value);
        }
        juce::MemoryBlock st; p.getStateInformation (st);
        PresetInfo info; info.name = name; info.category = t["category"].toString();
        const auto mb = HostPresets::container (st, HostPresets::metaInfo (info));
        dir.getChildFile (juce::File::createLegalFileName (name) + ".vstpreset").replaceWithData (mb.getData(), mb.getSize());

        const auto scFrom = t["sidechain"].toString(); const bool sc = scFrom.isNotEmpty() && stems.count (scFrom) > 0;
        if (sc) p.getBus (true, 1)->enable (true);
        p.prepareToPlay (sr, bs);
        struct Ev { juce::int64 at; bool on; juce::MidiMessage m; }; std::vector<Ev> ev;
        const double spb = 60.0 / bpm * sr;
        for (auto& n : *t["notes"].getArray())
        {
            const int ch = n.size() > 4 ? (int) n[4] : 1;
            ev.push_back ({ (juce::int64) std::llround ((double) n[0] * spb), true, juce::MidiMessage::noteOn (ch, (int) n[2], (float) n[3]) });
            ev.push_back ({ (juce::int64) std::llround (((double) n[0] + (double) n[1]) * spb), false, juce::MidiMessage::noteOff (ch, (int) n[2]) });
        }
        std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.at != b.at ? a.at < b.at : a.on < b.on; });
        struct Lane { juce::RangedAudioParameter* p; std::vector<std::pair<double, float>> pts; }; std::vector<Lane> lanes;
        if (auto* o = t["automation"].getDynamicObject()) for (auto& kv : o->getProperties())
        {
            Lane l; l.p = p.apvts.getParameter (kv.name.toString());
            for (auto& q : *kv.value.getArray()) l.pts.push_back ({ (double) q[0], (float) q[1] });
            lanes.push_back (std::move (l));
        }
        auto at = [] (const Lane& l, double beat)
        {
            if (beat <= l.pts.front().first) return l.pts.front().second;
            for (size_t i = 1; i < l.pts.size(); ++i) if (beat <= l.pts[i].first)
            { const auto& a = l.pts[i - 1]; const auto& b = l.pts[i]; const double f = b.first > a.first ? (beat - a.first) / (b.first - a.first) : 1.0; return (float) (a.second + (b.second - a.second) * f); }
            return l.pts.back().second;
        };
        Head h; h.bpm = bpm; h.sr = sr; p.setPlayHead (&h);
        juce::AudioBuffer<float> out (2, total); out.clear(); juce::AudioBuffer<float> b (juce::jmax (4, p.getTotalNumInputChannels()), bs); size_t k = 0;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int pos = 0; pos < total; pos += bs)
        {
            const int n = std::min (bs, total - pos); juce::AudioBuffer<float> part (b.getArrayOfWritePointers(), p.getTotalNumInputChannels() > 2 ? 4 : 2, n); part.clear(); juce::MidiBuffer m;
            if (sc) { auto bus = p.getBusBuffer (part, true, 1); for (int c = 0; c < bus.getNumChannels(); ++c) bus.copyFrom (c, 0, stems[scFrom], c, pos, n); }
            for (; k < ev.size() && ev[k].at < pos + n; ++k) m.addEvent (ev[k].m, (int) std::max<juce::int64> (0, ev[k].at - pos));
            for (auto& l : lanes) if (! l.pts.empty()) l.p->setValueNotifyingHost (at (l, (pos + n) / spb));
            h.pos = pos; p.processBlock (part, m);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, part, c, 0, n);
        }
        const double load = (juce::Time::getMillisecondCounterHiRes() - t0) / (total / sr * 10.0);
        p.setPlayHead (nullptr);
        writeWav (dir.getChildFile (juce::File::createLegalFileName (name) + ".wav"), out, sr);
        const float g = juce::Decibels::decibelsToGain ((float) t["db"]), pan = (float) t["pan"];
        const float gl = g * std::min (1.0f, 1.0f - pan), gr = g * std::min (1.0f, 1.0f + pan);
        mix.addFrom (0, 0, out, 0, 0, total, gl); mix.addFrom (1, 0, out, 1, 0, total, gr);
        double loud = 0; int cnt = 0; const int w = (int) (0.4 * sr);
        for (int i = 0; i + w < total; i += w / 2) { const float r = std::max (out.getRMSLevel (0, i, w), out.getRMSLevel (1, i, w)); if (r > 0.003f) { loud += (double) r * r; ++cnt; } }
        std::cout << name << "\t" << juce::String (juce::Decibels::gainToDecibels (out.getMagnitude (0, total)), 1) << "\t" << juce::String (10 * std::log10 (loud / std::max (1, cnt) + 1e-12), 1) << "\t" << juce::String (load, 2) << "\n" << std::flush;
        stems[name] = std::move (out);
    }
    writeWav (dir.getChildFile ("mix.wav"), mix, sr);
    std::cout << "MIX\t" << juce::String (juce::Decibels::gainToDecibels (mix.getMagnitude (0, total)), 1) << "\n";
    return 0;
}
