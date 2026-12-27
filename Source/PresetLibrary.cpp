#include "PresetLibrary.h"
#include "Params.h"
#include <CellLibrary.h>

namespace ef
{
const std::vector<PresetLibrary::Group>& PresetLibrary::groups()
{
    static const std::vector<Group> g {
        { "Drums",       { "Kick", "Snare", "Clap", "Hi-Hat", "Becken", "Percussion" } },
        { "Bass",        { "808", "Bass", "Reese" } },
        { "Synths",      { "Lead", "Pluck", "Brass & Stab", "Rhythmisch" } },
        { "Instrumente", { "Keys", "Orgel", "Glocken", "Gitarre", "Strings", "Stimmen & Chor" } },
        { T ("Flächen"), { "Pad", T ("Atmosphäre") } },
        { "Effekte",     { "FX", "Riser & Impact" } } };
    return g;
}

const juce::StringArray& PresetLibrary::categories()
{
    static const juce::StringArray c = [] { juce::StringArray all; for (auto& g : groups()) all.addArray (g.categories); return all; }();
    return c;
}

juce::String PresetLibrary::groupOf (const juce::String& category)
{
    for (auto& g : groups()) if (g.categories.contains (category)) return g.name;
    return {};
}

juce::String PresetLibrary::unsorted() { return "Unsortiert"; }

// the two lists below are mirrored in tools/library/taxonomy.py
static const char* const worldTable[][2] = {
    { "Spannungswerk",   "Analoge Oszillatoren, atmende Filter, Strom aus alten Trafos" },
    { "Glasfaser",       "Digital, metallisch und klar wie frisch geschliffenes Glas" },
    { "Bandsalat",       "Lo-Fi, leiernde Bänder und der Charme alter Kassetten" },
    { "Studio A",        "Fertig für den Mix: Hip-Hop, Trap, Pop und EDM" },
    { "Kellerlabor",     "Schräge Synthese für alles, was noch keinen Namen hat" },
    { "Starkstrom",      "Hart, verzerrt und durchsetzungsstark" },
    { "Strobo",          "Pumpend und tanzbar, gebaut für vier Viertel" },
    { "Schwerelos",      "Ruhige Flächen und weite Räume ohne Boden" },
    { "Biotop",          "Holz, Saite, Fell und Atem, aus Oszillatoren gezüchtet" },
    { "Glut",            "Dunkel, weich und warm, mit runden Höhen" },
    { "Neonleinwand",    "Elektronische Spannung für Film, Trailer und Games" },
    { "Kammerspiel",     "Streicher, Chöre und Orgeln für die große Szene" },
    { "Petrischale",     "Gestrichenes, Gekratztes und Obertöne unter dem Mikroskop" },
    { "Instrumentarium", "Spielbare Instrumente von der Gitarre bis zum Gamelan" },
    { "Rampenlicht",     "Tasten, Leads und Flächen, die auf der Bühne tragen" },
    { "Stimmlabor",      "Chöre, Vokale und Kehlklang" },
    { "Schaltkreis",     "Riser, Sweeps, Laser und durchgebrannte Platinen" },
    { "Rohmaterie",      "Schläge auf Holz und Metall, Gongs und Reibung" } };

const juce::StringArray& PresetLibrary::worlds()
{
    static const juce::StringArray w = [] { juce::StringArray a; for (auto& t : worldTable) a.add (T (t[0])); return a; }();
    return w;
}

juce::String PresetLibrary::worldText (const juce::String& world)
{
    const int i = worlds().indexOf (world);
    return i >= 0 ? T (worldTable[i][1]) : juce::String();
}

const juce::StringArray& PresetLibrary::classics()
{
    static const juce::StringArray c { "Arp + BPM", "Bells + Vibes", "Bowed Colors", "Distortion", "Electro Perc", "Electronic Chaos", "Ethnic World", "Guitars", "Hits + Stabs",
                                       "Human Voices", "Keyboards", "Noisescapes", "Organs", "Pads + Strings", "Percussive Organic", "Retro", "String Machines", "Synth Bass",
                                       "Synth Long", "Synth Mono", "Synth Poly", "Synth Short", "Textures Playable", "Textures Soundscapes", "Transition Effects", "Tape Keys" };
    return c;
}

void PresetLibrary::fileInEveryOrder (PresetInfo& p)
{
    // where a sound of this category belongs when its file does not say so
    struct Home { const char *category, *world, *classic; };
    static const Home homes[] = {
        { "Kick", "Studio A", "Electro Perc" }, { "Snare", "Studio A", "Electro Perc" }, { "Clap", "Studio A", "Electro Perc" }, { "Hi-Hat", "Studio A", "Electro Perc" },
        { "Becken", "Studio A", "Electro Perc" }, { "Percussion", "Biotop", "Percussive Organic" }, { "808", "Studio A", "Synth Bass" }, { "Bass", "Spannungswerk", "Synth Bass" },
        { "Reese", "Starkstrom", "Synth Bass" }, { "Lead", "Spannungswerk", "Synth Mono" }, { "Pluck", "Strobo", "Synth Short" }, { "Brass & Stab", "Studio A", "Hits + Stabs" },
        { "Rhythmisch", "Strobo", "Arp + BPM" }, { "Keys", "Rampenlicht", "Keyboards" }, { "Orgel", "Rampenlicht", "Organs" }, { "Glocken", "Instrumentarium", "Bells + Vibes" },
        { "Gitarre", "Instrumentarium", "Guitars" }, { "Strings", "Kammerspiel", "Pads + Strings" }, { "Stimmen & Chor", "Stimmlabor", "Human Voices" }, { "Pad", "Schwerelos", "Pads + Strings" },
        { "Atmosph\xc3\xa4re", "Schwerelos", "Textures Soundscapes" }, { "FX", "Schaltkreis", "Electronic Chaos" }, { "Riser & Impact", "Schaltkreis", "Transition Effects" } };
    auto keepKnown = [] (juce::StringArray& a, const juce::StringArray& known) { for (int i = a.size(); --i >= 0;) if (! known.contains (a[i])) a.remove (i); };
    keepKnown (p.worlds, worlds()); keepKnown (p.classics, classics()); keepKnown (p.genres, genres());
    if (! categories().contains (p.category)) p.category = unsorted();
    for (auto& h : homes)
        if (p.category == T (h.category))
        {
            if (p.worlds.isEmpty()) p.worlds.add (h.world);
            if (p.classics.isEmpty()) p.classics.add (h.classic);
        }
    for (auto* a : { &p.worlds, &p.classics, &p.genres }) if (a->isEmpty()) a->add (unsorted());
}

const juce::StringArray& PresetLibrary::genres()
{
    static const juce::StringArray g { "Hip-Hop", "Trap", "Drill", "Boom Bap", "Lo-Fi", "R&B", "Afro & Dancehall", "Pop", "EDM", "Future Bass",
                                       "House", "Techno", "Trance", "Hardstyle", "Dubstep", "Drum and Bass", "UK Garage", "Synthwave", "Ambient", "Cinematic", "Metal" };
    return g;
}

juce::String PresetLibrary::ownBank() { return T ("Eigene"); }

juce::File PresetLibrary::presetFolder()
{
    const auto docs = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    auto f = docs.getChildFile ("CELL").getChildFile ("Presets");
    // presets saved under the former name "Echoform" move along once
    const auto old = docs.getChildFile ("Echoform").getChildFile ("Presets");
    if (! f.isDirectory() && old.isDirectory()) { f.getParentDirectory().createDirectory(); old.copyDirectoryTo (f); }
    f.createDirectory();
    return f;
}

juce::File PresetLibrary::favouritesFile()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("CELL");
    d.createDirectory();
    return d.getChildFile ("PresetFavourites.xml");
}

static void finish (PresetInfo& p)
{
    PresetLibrary::fileInEveryOrder (p);
    p.haystack = (p.name + " " + p.category + " " + PresetLibrary::groupOf (p.category) + " " + p.worlds.joinIntoString (" ") + " " + p.classics.joinIntoString (" ") + " " + p.genres.joinIntoString (" ") + " " + p.tags.joinIntoString (" ") + " " + p.bank).toLowerCase();
}

std::vector<PresetInfo> PresetLibrary::parseFactory (const juce::String& json)
{
    std::vector<PresetInfo> out;
    const auto root = juce::JSON::parse (json);
    auto* list = root["presets"].getArray();
    if (list == nullptr) return out;
    out.reserve ((size_t) list->size());
    for (auto& v : *list)
    {
        PresetInfo p;
        p.name = v["n"].toString(); p.category = v["c"].toString(); p.bank = factoryBank();
        p.genres = juce::StringArray::fromTokens (v["g"].toString(), "|", "");
        p.worlds = juce::StringArray::fromTokens (v["w"].toString(), "|", "");
        p.classics = juce::StringArray::fromTokens (v["s"].toString(), "|", "");
        p.tags = juce::StringArray::fromTokens (v["t"].toString(), " ", "");
        p.note = (int) v["k"]; p.hold = (float) v["h"];
        p.brightness = (float) v["b"]; p.length = (float) v["l"];
        p.id = "cell/" + p.category + "/" + p.name;
        if (auto* o = v["p"].getDynamicObject())
            for (auto& kv : o->getProperties()) p.values.push_back ({ kv.name.toString(), (float) kv.value });
        finish (p);
        out.push_back (std::move (p));
    }
    return out;
}

PresetLibrary::PresetLibrary()
{
    presets = parseFactory (juce::String::fromUTF8 (CellLibrary::factory_json, CellLibrary::factory_jsonSize));
    numFactory = presets.size();
    loadFavourites();
    rescanUserFolder();
}

bool PresetLibrary::readHeader (const juce::File& f, PresetInfo& p)
{
    // presets can carry a wavetable or a sample, so only the opening tag is read here
    juce::FileInputStream in (f);
    if (! in.openedOk()) return false;
    juce::MemoryBlock mb; in.readIntoMemoryBlock (mb, 24576);
    const auto head = juce::String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize());
    const int a = head.indexOf ("<ECHOFORM_PRESET");
    if (a < 0) return false;
    auto tag = head.substring (a).upToFirstOccurrenceOf (">", false, false).trimCharactersAtEnd ("/");
    auto xml = juce::parseXML (tag + "/>");
    if (xml == nullptr) return false;
    p.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
    if (const auto e = xml->getStringAttribute ("engine"); e.isNotEmpty()) p.engine = e == "sampler" ? PresetInfo::sampler : (e == "kit" ? PresetInfo::drumKit : (e == "bass" ? PresetInfo::bassLab : PresetInfo::synth));
    else
    {
        // files from before that attribute existed: the switches of the modules stand near the top
        auto on = [&head] (const char* id) { const int i = head.indexOf ("id=\"" + juce::String (id) + "\""); if (i < 0) return false; return head.substring (i, i + 60).fromFirstOccurrenceOf ("v=\"", false, false).getFloatValue() > 0.5f; };
        p.engine = on ("smpOn") ? PresetInfo::sampler : (! on ("synthOn") && on ("bassOn") ? PresetInfo::bassLab : PresetInfo::synth);
    }
    p.category = xml->getStringAttribute ("category");
    p.genres = juce::StringArray::fromTokens (xml->getStringAttribute ("genres"), "|", ""); p.genres.removeEmptyStrings();
    p.worlds = juce::StringArray::fromTokens (xml->getStringAttribute ("worlds"), "|", "");
    p.classics = juce::StringArray::fromTokens (xml->getStringAttribute ("classics"), "|", "");
    p.tags = juce::StringArray::fromTokens (xml->getStringAttribute ("tags"), " ", ""); p.tags.removeEmptyStrings();
    p.note = juce::jlimit (0, 127, xml->getIntAttribute ("note", 60));
    p.hold = (float) xml->getDoubleAttribute ("hold", 0.6);
    p.brightness = (float) xml->getDoubleAttribute ("brightness");
    p.length = (float) xml->getDoubleAttribute ("length");
    p.file = f;
    return true;
}

void PresetLibrary::rescanUserFolder()
{
    presets.resize (numFactory);
    const auto folder = presetFolder();
    auto files = folder.findChildFiles (juce::File::findFiles, true, "*.efpreset");
    files.sort();
    for (auto& f : files)
    {
        PresetInfo p;
        if (! readHeader (f, p)) continue;
        const auto rel = f.getRelativePathFrom (folder).replaceCharacter ('\\', '/');
        p.bank = rel.containsChar ('/') ? rel.upToFirstOccurrenceOf ("/", false, false) : ownBank();
        p.id = "file/" + rel;
        finish (p);
        presets.push_back (std::move (p));
    }
    index.clear();
    for (size_t i = 0; i < presets.size(); ++i) index[presets[i].id] = i;
    ++versionCounter;
}

const PresetInfo* PresetLibrary::find (const juce::String& id) const
{
    auto it = index.find (id);
    return it != index.end() ? &presets[it->second] : nullptr;
}

juce::StringArray PresetLibrary::banks() const
{
    juce::StringArray b { factoryBank() };
    for (size_t i = numFactory; i < presets.size(); ++i) b.addIfNotAlreadyThere (presets[i].bank);
    return b;
}

int PresetLibrary::numFavourites() const
{
    int n = 0;
    for (auto& f : favourites) n += index.count (f) ? 1 : 0;
    return n;
}

void PresetLibrary::setFavourite (const juce::String& id, bool on)
{
    // another plug-in instance or the standalone app may have changed the file meanwhile
    loadFavourites();
    if (on) favourites.insert (id); else favourites.erase (id);
    saveFavourites();
    ++versionCounter;
}

void PresetLibrary::loadFavourites()
{
    auto xml = juce::XmlDocument::parse (favouritesFile());
    if (xml == nullptr) return;
    favourites.clear();
    for (auto* e : xml->getChildWithTagNameIterator ("F")) favourites.insert (e->getStringAttribute ("id"));
}

void PresetLibrary::saveFavourites() const
{
    juce::XmlElement root ("CELL_FAVOURITES");
    for (auto& f : favourites) root.createNewChildElement ("F")->setAttribute ("id", f);
    root.writeTo (favouritesFile());
}
} // namespace ef
