#include "PresetLibrary.h"
#include "Params.h"
#include <CellLibrary.h>

namespace ef
{
const juce::StringArray& PresetLibrary::categories()
{
    static const juce::StringArray c { "Kick", "Snare", "Clap", "Hi-Hat", "Becken", "Percussion", "808", "Bass", "Reese", "Lead",
                                       "Pluck", "Keys", "Glocken", "Pad", "Strings & Chor", "Brass & Stab", "Rhythmisch", "FX", "Riser & Impact", T ("Atmosphäre") };
    return c;
}

const juce::StringArray& PresetLibrary::genres()
{
    static const juce::StringArray g { "Hip-Hop", "Trap", "Drill", "Boom Bap", "Lo-Fi", "R&B", "Afro & Dancehall", "Pop", "EDM", "Future Bass",
                                       "House", "Techno", "Trance", "Hardstyle", "Dubstep", "Drum and Bass", "UK Garage", "Synthwave", "Ambient", "Cinematic" };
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
    p.haystack = (p.name + " " + p.category + " " + p.genres.joinIntoString (" ") + " " + p.tags.joinIntoString (" ") + " " + p.bank).toLowerCase();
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
    juce::MemoryBlock mb; in.readIntoMemoryBlock (mb, 8192);
    const auto head = juce::String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize());
    const int a = head.indexOf ("<ECHOFORM_PRESET");
    if (a < 0) return false;
    auto tag = head.substring (a).upToFirstOccurrenceOf (">", false, false).trimCharactersAtEnd ("/");
    auto xml = juce::parseXML (tag + "/>");
    if (xml == nullptr) return false;
    p.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
    p.category = xml->getStringAttribute ("category");
    p.genres = juce::StringArray::fromTokens (xml->getStringAttribute ("genres"), "|", ""); p.genres.removeEmptyStrings();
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
