#include "HostPresets.h"
#include "Params.h"
#include "Presets.h"

namespace ef
{
juce::File HostPresets::folder()
{
   #if JUCE_MAC
    auto root = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets");
   #elif JUCE_WINDOWS
    auto root = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VST3 Presets");
   #else
    auto root = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3/presets");
   #endif
    // sounds that were put there under the first maker's name stay where they are, so none appears twice
    if (const auto old = root.getChildFile ("CELL Audio").getChildFile ("CELL"); old.getChildFile ("Drums").isDirectory()) return old;
    return root.getChildFile ("Redline Rig").getChildFile ("CELL");
}

std::vector<PresetInfo> HostPresets::classics()
{
    static const char* const kind[][2] = { { "Warmer Pad", "Pad" }, { "Glas-Glocke", "Glocken" }, { "Sub-Bass", "Bass" }, { "Saure Linie", "Bass" }, { "Pluck", "Pluck" },
        { "Geister-Chor", "Stimmen & Chor" }, { "Metall-Perkussion", "Percussion" }, { "Kick-Synth", "Kick" }, { "Wind", "Atmosph\xc3\xa4re" },
        { "Lead Sync-Sweep", "Lead" }, { "Evolving Drone", "Atmosph\xc3\xa4re" } };
    std::vector<PresetInfo> out;
    for (auto& f : factoryPresets())
        for (auto& k : kind)
            if (juce::String (f.name) == k[0])
            {
                PresetInfo p; p.name = T (f.name); p.category = T (k[1]); p.id = "cell/" + p.category + "/" + p.name;
                for (auto& [id, v] : f.values) p.values.push_back ({ id, v });
                out.push_back (std::move (p));
            }
    return out;
}

bool HostPresets::installed() { return folder().getChildFile ("Drums").isDirectory(); }

juce::String HostPresets::metaInfo (const PresetInfo& p)
{
    struct Kind { const char *category, *main, *sub; };
    static const Kind kinds[] = {
        { "Kick", "Drum&Perc", "Kick Drum" }, { "Snare", "Drum&Perc", "Snare Drum" }, { "Clap", "Drum&Perc", "Clap" }, { "Hi-Hat", "Drum&Perc", "HiHats" },
        { "Becken", "Drum&Perc", "Cymbals" }, { "Percussion", "Drum&Perc", "Percussion" }, { "808", "Bass", "Synth Bass" }, { "Bass", "Bass", "Synth Bass" },
        { "Reese", "Bass", "Synth Bass" }, { "Lead", "Synth Lead", "Analog" }, { "Pluck", "Synth Comp", "Analog" }, { "Brass & Stab", "Musical FX", "Hits&Stabs" },
        { "Rhythmisch", "Synth Lead", "Arpeggio" }, { "Keys", "Keyboard", "Other" }, { "Orgel", "Organ", nullptr }, { "Glocken", "Chromatic Perc", "Synth Bell" },
        { "Gitarre", "Guitar/Plucked", nullptr }, { "Strings", "Strings", nullptr }, { "Stimmen & Chor", "Vocal", "Choir" }, { "Pad", "Synth Pad", "Analog" },
        { "Atmosph\xc3\xa4re", "Synth Pad", "Motion" }, { "FX", "Sound FX", "Synthetic" }, { "Riser & Impact", "Musical FX", "Sweeps" } };
    struct Style { const char *genre, *main, *sub; };
    static const char* const urban = "Urban (Hip-Hop / R&B)"; static const char* const dance = "Electronica/Dance";
    static const Style styles[] = {
        { "Hip-Hop", urban, "Rap/Hip Hop" }, { "Trap", urban, "Trap" }, { "Drill", urban, "Trap" }, { "Boom Bap", urban, "EastCoast Hip-Hop" }, { "Lo-Fi", "Ambient/ChillOut", nullptr },
        { "R&B", urban, "Modern R&B" }, { "Afro & Dancehall", "Pop", "Dancehall" }, { "Pop", "Pop", nullptr }, { "EDM", dance, "EDM" }, { "Future Bass", dance, "EDM" },
        { "House", dance, "House" }, { "Techno", dance, "Techno" }, { "Trance", dance, "Trance" }, { "Hardstyle", dance, "Hardstyle" }, { "Dubstep", dance, "Dubstep" },
        { "Drum and Bass", dance, nullptr }, { "UK Garage", dance, "Garage" }, { "Synthwave", dance, "Synthwave" }, { "Ambient", "Ambient/ChillOut", nullptr }, { "Cinematic", "Soundtrack", nullptr }, { "Metal", "Rock/Metal", nullptr } };
    static const char* const traits[][2] = {
        { "warm", "Warm" }, { "dunkel", "Dark" }, { "dumpf", "Dark" }, { "hell", "Bright" }, { "strahlend", "Bright" }, { "verzerrt", "Distorted" }, { "dreckig", "Distorted" }, { "klar", "Clear" },
        { "weich", "Soft" }, { "zart", "Soft" }, { "eisig", "Cold" }, { "glasig", "Glass" }, { "holz", "Wooden" }, { "holzig", "Wooden" }, { "blech", "Metallic" }, { "analog", "Analog" },
        { "digital", "Digital" }, { "modern", "Modern" }, { "retro", "Vintage" }, { "70er", "Vintage" }, { "80er", "Vintage" }, { "alt", "Old" }, { "elektrisch", "Electric" }, { "ensemble", "Ensemble" },
        { "solo", "Single" }, { "trocken", "Dry" }, { "bewegt", "Moving" }, { "wandernd", "Moving" }, { "pulsierend", "Moving" }, { "hauchig", "Noisy" }, { "staubig", "Noisy" }, { "tempo", "Sequenced" } };

    juce::XmlElement root ("MetaInfo");
    auto add = [&root] (const char* id, const juce::String& value, bool fixed)
    {
        auto* a = root.createNewChildElement ("Attribute");
        a->setAttribute ("id", id); a->setAttribute ("value", value); a->setAttribute ("type", "string"); a->setAttribute ("flags", fixed ? "writeProtected" : "");
    };
    add ("MediaType", "VstPreset", true);
    for (auto& k : kinds)
        if (p.category == T (k.category)) { add ("MusicalCategory", k.main, false); if (k.sub != nullptr) add ("MusicalInstrument", juce::String (k.main) + "|" + k.sub, false); break; }
    juce::StringArray chars;
    for (auto& t : traits) if (p.tags.contains (T (t[0]))) chars.addIfNotAlreadyThere (t[1]);
    if (p.tags.contains ("kurz") || (p.length > 0 && p.length < 0.35f)) chars.add ("Short"); else if (p.tags.contains ("lang") || p.length > 3.0f) chars.add ("Long");
    if (! chars.isEmpty()) add ("MusicalCharacter", chars.joinIntoString ("|"), false);
    if (! p.genres.isEmpty())
        for (auto& s : styles)
            if (p.genres[0] == s.genre) { add ("MusicalStyle", s.main, false); if (s.sub != nullptr) add ("MusicalSubStyle", juce::String (s.main) + "|" + s.sub, false); break; }
    add ("PlugInCategory", "Instrument|Synth|Sampler", true);
    add ("PlugInName", "CELL", true);
    add ("PlugInVendor", "Redline Rig", true);
    return root.toString (juce::XmlElement::TextFormat());
}

juce::MemoryBlock HostPresets::container (const juce::MemoryBlock& state, const juce::String& meta)
{
    // VST3 preset file: header with the class id, the chunks, and a list saying where they are
    const auto info = "\xef\xbb\xbf" + meta.toStdString();
    juce::MemoryBlock mb; juce::MemoryOutputStream o (mb, false);
    const juce::int64 comp = 48, cont = comp + (juce::int64) state.getSize(), list = cont + (juce::int64) info.size();
    o.write ("VST3", 4); o.writeInt (1); o.write ("ABCDEF019182FAEB4563686645636631", 32); o.writeInt64 (list);
    o.write (state.getData(), state.getSize()); o.write (info.data(), info.size());
    o.write ("List", 4); o.writeInt (3);
    o.write ("Comp", 4); o.writeInt64 (comp); o.writeInt64 ((juce::int64) state.getSize());
    o.write ("Cont", 4); o.writeInt64 (cont); o.writeInt64 (0);
    o.write ("Info", 4); o.writeInt64 (cont); o.writeInt64 ((juce::int64) info.size());
    o.flush();
    return mb;
}

int HostPresets::write (const juce::ValueTree& base, const std::vector<PresetInfo>& presets, const juce::File& to, const std::function<bool (int, int)>& progress)
{
    int done = 0; const int all = (int) presets.size();
    for (auto& p : presets)
    {
        if (progress && ! progress (done, all)) return done;
        if (! p.isFactory()) continue;
        auto t = base.createCopy();
        std::map<juce::String, float> v; for (auto& [id, x] : p.values) v[id] = x;
        for (auto c : t)
            if (c.hasProperty ("value"))
                if (auto it = v.find (c["id"].toString()); it != v.end()) c.setProperty ("value", it->second, nullptr);
        t.setProperty ("presetId", p.id, nullptr); t.setProperty ("presetName", p.name, nullptr);
        t.setProperty ("fxMakeup", (v.count ("reverbMix") ? v["reverbMix"] : findDef ("reverbMix")->def) > 0.001f ? 2.0f : 1.0f, nullptr);
        auto xml = t.createXml(); if (xml == nullptr) continue;
        juce::MemoryBlock state; juce::AudioProcessor::copyXmlToBinary (*xml, state);
        const auto dir = to.getChildFile (PresetLibrary::groupOf (p.category)).getChildFile (juce::File::createLegalFileName (p.category));
        dir.createDirectory();
        const auto mb = container (state, metaInfo (p));
        if (dir.getChildFile (juce::File::createLegalFileName (p.name) + ".vstpreset").replaceWithData (mb.getData(), mb.getSize())) ++done;
    }
    return done;
}
} // namespace ef
