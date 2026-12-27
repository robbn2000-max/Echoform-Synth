#include "SampleLibrary.h"
#include "SoundMatcher.h"
#include <regex>
#include <unordered_map>

namespace ef
{
static const char* kNoteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H" };

juce::String LibEntry::keyName() const
{
    if (key < 0) return {};
    return juce::String (kNoteNames[key % 12]) + (minor ? "m" : "");
}

const juce::StringArray& SampleLibrary::categories()
{
    static const juce::StringArray c {
        "Kick", "Snare & Clap", juce::String::fromUTF8 ("Hi-Hat & Becken"), "Percussion", "Drum-Loop",
        "Bass & 808", "Melodisch", "Pad & Atmo", "Vocals", "FX", "Sonstiges" };
    return c;
}

juce::String SampleLibrary::categoryFromName (const juce::String& n)
{
    auto has = [&n] (std::initializer_list<const char*> words)
    {
        for (auto* w : words)
        {
            const int i = n.indexOf (w);
            if (i < 0) continue;
            // whole-token check for short words
            const int len = (int) strlen (w);
            if (len > 3) return true;
            const bool startOk = i == 0 || ! juce::CharacterFunctions::isLetter (n[i - 1]);
            const bool endOk = i + len >= n.length() || ! juce::CharacterFunctions::isLetter (n[i + len]);
            if (startOk && endOk) return true;
        }
        return false;
    };
    const auto& c = categories();
    if (has ({ "808", "reese", "sub bass", "subbass", "bass", "sub" })) return c[5];
    if (has ({ "kick", "bassdrum", "bd", "kik" })) return c[0];
    if (has ({ "snare", "snr", "sd", "clap", "clp", "rim" })) return c[1];
    if (has ({ "hihat", "hi-hat", "hi hat", "hat", "hh", "cymbal", "crash", "ride", "open hat", "oh", "chh", "ohh" })) return c[2];
    if (has ({ "perc", "tom", "conga", "bongo", "shaker", "tamb", "cowbell", "clave", "wood", "block", "snap" })) return c[3];
    if (has ({ "drum loop", "drumloop", "drums", "beat", "groove", "break", "top loop", "toploop" })) return c[4];
    if (has ({ "vox", "vocal", "voice", "chant", "choir", "adlib", "acapella", "stimme" })) return c[8];
    if (has ({ "fx", "riser", "impact", "sweep", "whoosh", "downlifter", "uplifter", "noise", "transition", "boom", "hit", "foley", "sfx" })) return c[9];
    if (has ({ "pad", "atmo", "ambient", "drone", "texture", "soundscape" })) return c[7];
    if (has ({ "synth", "lead", "pluck", "arp", "keys", "piano", "chord", "guitar", "bell", "string", "melody", "melodic", "brass", "flute", "organ", "rhodes", "stab" })) return c[6];
    return {};
}

juce::String SampleLibrary::padCategory (const juce::String& name)
{
    const auto n = name.toLowerCase(), c = categoryFromName (n);
    if (n.contains ("808")) return "808";
    const int i = categories().indexOf (c);
    if (i == 1) return n.contains ("cla") || n.contains ("clp") ? "Clap" : "Snare";
    if (i == 2) return n.contains ("crash") || n.contains ("ride") || n.contains ("cymb") ? "Becken" : "Hi-Hat";
    static const char* const map[] = { "Kick", "Snare", "Hi-Hat", "Percussion", "Rhythmisch", "Bass", "Pluck", "Pad", "Stimmen & Chor", "FX", "" };
    return i >= 0 ? juce::String (map[i]) : juce::String();
}

void SampleLibrary::parseName (const juce::String& name, float& bpm, int& key, bool& minor, bool& loopHint)
{
    const std::string s = name.toLowerCase().toStdString();
    static const std::regex bpmRe ("(\\d{2,3})\\s*-?\\s*bpm");
    static const std::regex bpmRe2 ("(?:^|[ _\\-])(\\d{2,3})(?:[ _\\-]|$)");
    std::smatch m;
    bpm = 0;
    if (std::regex_search (s, m, bpmRe)) bpm = (float) std::stoi (m[1]);
    loopHint = s.find ("loop") != std::string::npos || bpm > 0;
    if (bpm == 0 && loopHint && std::regex_search (s, m, bpmRe2))
    {
        const int v = std::stoi (m[1]);
        if (v >= 60 && v <= 200) bpm = (float) v;
    }
    if (bpm < 40 || bpm > 250) bpm = 0;

    key = -1; minor = false;
    const std::string orig = name.toStdString();
    static const std::regex keyRe ("(?:^|[ _\\-\\.\\(\\[])([A-Ga-g])([#b]|sharp|flat)?\\s?(maj|major|min|minor|moll|dur|m)?(?=$|[ _\\-\\.\\)\\]])");
    auto begin = std::sregex_iterator (orig.begin(), orig.end(), keyRe);
    for (auto it = begin; it != std::sregex_iterator(); ++it)
    {
        const auto& mm = *it;
        const std::string acc = mm[2].str(), qual = mm[3].str();
        const bool upper = std::isupper ((unsigned char) mm[1].str()[0]) != 0;
        if (acc.empty() && qual.empty()) continue;            // a bare letter is too ambiguous
        if (! upper && qual.empty()) continue;
        static const int base[] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
        int k = base[std::tolower ((unsigned char) mm[1].str()[0]) - 'a'];
        if (acc == "#" || acc == "sharp") k += 1;
        if (acc == "b" || acc == "flat") k += 11;
        key = k % 12;
        minor = qual == "m" || qual == "min" || qual == "minor" || qual == "moll";
    }
}

void SampleLibrary::analyseFile (LibEntry& e, juce::AudioFormatManager& fm)
{
    e.analysed = true;
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (e.path)));
    if (r == nullptr || r->sampleRate <= 0) return;
    e.duration = (float) (r->lengthInSamples / r->sampleRate);
    if (unsuitableByDuration (e.duration, e.loop)) { e.excluded = true; return; }
    const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 8.0));
    if (len < 256) return;
    juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    auto mono = prepareMono (buf, r->sampleRate, 8.0);
    if (mono.size() < 256) return;
    auto a = analyseSound (mono, r->sampleRate);
    e.brightness = a.centroid;

    // rhythmic content: count onsets in the energy envelope
    const int hop = (int) (r->sampleRate * 0.01);
    std::vector<float> env;
    for (size_t i = 0; i + (size_t) hop <= mono.size(); i += (size_t) hop)
    {
        double s = 0; for (int j = 0; j < hop; ++j) s += mono[i + (size_t) j] * mono[i + (size_t) j];
        env.push_back ((float) std::sqrt (s / hop));
    }
    int onsets = 0; float prev = 0;
    for (size_t i = 1; i < env.size(); ++i) { if (env[i] > 0.15f && env[i] > prev * 2.0f) ++onsets; prev = env[i] * 0.7f + prev * 0.3f; }
    const float endLevel = env.empty() ? 0 : env.back();
    const bool sustainedEnd = endLevel > 0.05f;

    if (! e.loop && e.duration > 1.5f && e.duration < 60.0f && (onsets >= 4 || sustainedEnd) && a.attack < 0.05f && onsets >= 3) e.loop = true;
    if (e.loop && e.bpm <= 0 && e.duration > 0.5f)
        for (int bars : { 1, 2, 4, 8, 16, 32 })
        {
            const float b = 240.0f * bars / e.duration;
            if (b >= 78.0f && b <= 175.0f) { e.bpm = std::round (b * 10.0f) / 10.0f; break; }
        }
    if (e.key < 0 && a.pitched && ! e.loop) { e.key = a.midiNote % 12; e.minor = false; }

    if (e.category.isEmpty())
    {
        const auto& c = categories();
        const bool noisy = a.noisiness > 0.25f;
        if (e.loop) e.category = (noisy || a.centroid > 2500) ? c[4] : (a.pitched && a.f0 < 130 ? c[5] : c[6]);
        else if (e.duration < 2.0f)
        {
            if (a.centroid < 350 && a.attack < 0.02f) e.category = a.pitched && e.duration > 0.6f ? c[5] : c[0];
            else if (a.pitched && a.f0 < 110) e.category = c[5];
            else if (noisy && a.centroid > 5000) e.category = c[2];
            else if (noisy && a.centroid > 1200) e.category = c[1];
            else if (a.pitched) e.category = c[6];
            else e.category = c[3];
        }
        else e.category = a.pitched ? (a.attack > 0.15f ? c[7] : c[6]) : c[9];
    }
}

juce::File SampleLibrary::indexFile()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("CELL");
    d.createDirectory();
    return d.getChildFile ("SampleIndex.xml");
}

SampleLibrary::SampleLibrary() : juce::Thread ("Echoform Sample Library")
{
    formats.registerBasicFormats();
    load();
    if (! folders.isEmpty()) rescan();
}

SampleLibrary::~SampleLibrary() { stopThread (5000); save(); }

juce::StringArray SampleLibrary::getFolders() const { std::lock_guard<std::mutex> l (lock); return folders; }

void SampleLibrary::addFolder (const juce::File& f)
{
    { std::lock_guard<std::mutex> l (lock); folders.addIfNotAlreadyThere (f.getFullPathName()); }
    save(); rescan();
}

void SampleLibrary::removeFolder (const juce::String& path)
{
    {
        std::lock_guard<std::mutex> l (lock);
        folders.removeString (path);
        entries.erase (std::remove_if (entries.begin(), entries.end(), [&] (const LibEntry& e) { return e.path.startsWith (path); }), entries.end());
    }
    ++versionCounter; save(); rescan();
}

void SampleLibrary::addWholeComputer()
{
    juce::Array<juce::File> roots;
    juce::File::findFileSystemRoots (roots);
    {
        std::lock_guard<std::mutex> l (lock);
       #if JUCE_WINDOWS
        for (auto& r : roots) folders.addIfNotAlreadyThere (r.getFullPathName());
       #else
        folders.addIfNotAlreadyThere (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName());
        for (auto& r : roots) if (r.getFullPathName() != "/") folders.addIfNotAlreadyThere (r.getFullPathName());
       #if JUCE_MAC
        folders.addIfNotAlreadyThere ("/Library/Audio");
        folders.addIfNotAlreadyThere ("/Volumes");
       #endif
       #endif
        // drop folders that are inside other folders
        juce::StringArray clean;
        for (auto& f : folders)
        {
            bool inside = false;
            for (auto& g : folders) if (g != f && juce::File (f).isAChildOf (juce::File (g))) inside = true;
            if (! inside) clean.add (f);
        }
        folders = clean;
    }
    save(); rescan();
}

void SampleLibrary::rescan()
{
    restart = true;
    if (! isThreadRunning()) { restart = false; startThread (juce::Thread::Priority::background); }
}

std::vector<LibEntry> SampleLibrary::snapshot() const
{
    std::lock_guard<std::mutex> l (lock);
    std::vector<LibEntry> out; out.reserve (entries.size());
    for (auto& e : entries) if (! e.excluded) out.push_back (e);
    return out;
}

// ---- what is not a production sample
bool SampleLibrary::unsuitableByName (const juce::String& p)
{
    static const char* const words[] = {
        "podcast", "episode", "folge ", "interview", "audiobook", "hoerbuch", "h\xc3\xb6rbuch", "lecture", "vorlesung", "webinar", "meeting",
        "zoom_", "zoom ", "voice memo", "voicememo", "sprachmemo", "sprachnachricht", "whatsapp", "telegram", "ptt-", "aud-",
        "free beat", "freebeat", "free_beat", "type beat", "typebeat", "type_beat", "beat tape", "beattape", "instrumental", "(prod", "[prod",
        "prod.", "prod by", "prod_by", "mixtape", "full song", "full track", "final mix", "mixdown", "master_", "_master", "(master", "mastered",
        "remix", "radio edit", "extended mix", "original mix", "album", "live at", "live set", "dj set", "dj mix", "playlist", "soundtrack",
        "karaoke", "acapella full", "/itunes/", "/music/music/", "/podcasts/", "/voice memos/", "/sprachmemos/", "/audiobooks/",
        "/downloads/youtube", "ytmp3", "y2mate", "youtube", "spotify", "soundcloud" };
    // files that call themselves loops / one-shots or live in a sample manager are kept unless clearly speech
    const auto file = p.fromLastOccurrenceOf ("/", false, false);
    const bool sampleHint = file.contains ("loop") || file.contains ("oneshot") || file.contains ("one shot") || file.contains ("one_shot")
                         || p.contains ("/splice/") || p.contains ("/samples/");
    int i = 0;
    for (auto* w : words)
    {
        const bool hard = i++ < 21;           // the first words (speech, recordings) always exclude
        if ((hard || ! sampleHint) && p.contains (juce::String::fromUTF8 (w))) return true;
    }
    // "01 - Artist - Title" style track numbering of ripped albums
    const auto name = p.fromLastOccurrenceOf ("/", false, false);
    if (name.length() > 6 && juce::CharacterFunctions::isDigit (name[0]) && juce::CharacterFunctions::isDigit (name[1]) && (name.substring (2, 5) == " - " || name.substring (2, 4) == ". "))
        return true;
    return false;
}

bool SampleLibrary::unsuitableByDuration (float seconds, bool loopHint)
{
    // songs, beats and podcasts run for minutes; one-shots and loops (even 32 bars at 70 BPM) stay below that
    if (seconds > 120.0f) return true;
    if (seconds > 45.0f && ! loopHint) return true;
    return false;
}

juce::String SampleLibrary::statusText() const
{
    size_t n = 0, x = 0; { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) (e.excluded ? x : n)++; }
    juce::String s = juce::String ((int) n) + " Samples";
    if (x > 0) s << juce::String::fromUTF8 (" · ") << (int) x << juce::String::fromUTF8 (" Songs/Podcasts/Beats aussortiert");
    if (isThreadRunning())
        s << (phase == 1 ? juce::String::fromUTF8 (" · durchsuche Ordner …")
                         : juce::String::fromUTF8 (" · analysiere ") + juce::String (done.load()) + " / " + juce::String (total.load()));
    return s;
}

void SampleLibrary::setFavourite (const juce::String& path, bool fav)
{
    { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) if (e.path == path) e.favourite = fav; }
    ++versionCounter;
    save();
}

bool SampleLibrary::skipDirectory (const juce::File& d)
{
    const auto n = d.getFileName().toLowerCase();
    static const juce::StringArray skip { "windows", "program files", "program files (x86)", "programdata", "$recycle.bin", "system volume information",
        "appdata", "system", "proc", "sys", "dev", "usr", "bin", "sbin", "lib", "etc", "var", "tmp", "private", "cores", "applications",
        "node_modules", ".git", ".cache", ".trash", "library",
        "itunes", "podcasts", "voice memos", "sprachmemos", "audiobooks", "apple music", "spotify", "whatsapp", "telegram" };
    if (n.startsWith (".")) return true;
    if (n == juce::String::fromUTF8 ("h\xc3\xb6rb\xc3\xbc" "cher")) return true;
    if (! skip.contains (n)) return false;
    // keep the audio part of the macOS library
    return true;
}

void SampleLibrary::run()
{
    const juce::String exts = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
    while (true)
    {
        restart = false;
        phase = 1; done = 0; total = 0;
        auto dirs = getFolders();
        std::unordered_map<std::string, LibEntry> old;
        { std::lock_guard<std::mutex> l (lock); for (auto& e : entries) old[e.path.toStdString()] = e; }

        std::vector<LibEntry> found;
        for (auto& dir : dirs)
        {
            // manual recursion so system folders can be skipped
            juce::Array<juce::File> stack { juce::File (dir) };
            while (! stack.isEmpty() && ! threadShouldExit() && ! restart)
            {
                auto d = stack.removeAndReturn (stack.size() - 1);
                for (const auto& it : juce::RangedDirectoryIterator (d, false, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
                {
                    const auto& f = it.getFile();
                    if (it.isDirectory())
                    {
                        if (! skipDirectory (f) || f.getFullPathName() == "/Library/Audio") stack.add (f);
                        continue;
                    }
                    if (! f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) continue;
                    const auto key = f.getFullPathName().toStdString();
                    const auto mt = it.getModificationTime().toMilliseconds();
                    auto o = old.find (key);
                    if (o != old.end() && o->second.modTime == mt)
                    {
                        auto e = o->second;     // known file: apply the current filters (older indexes had none)
                        e.excluded = unsuitableByName (f.getFullPathName().toLowerCase().replaceCharacter ('\\', '/'))
                                  || (e.analysed && unsuitableByDuration (e.duration, e.loop));
                        found.push_back (std::move (e)); continue;
                    }
                    LibEntry e;
                    e.path = f.getFullPathName(); e.name = f.getFileNameWithoutExtension();
                    e.folder = f.getParentDirectory().getFileName(); e.modTime = mt;
                    if (o != old.end()) e.favourite = o->second.favourite;
                    const auto lower = (e.folder + " " + e.name).toLowerCase();
                    parseName (e.name, e.bpm, e.key, e.minor, e.loop);
                    if (lower.contains ("loop")) e.loop = true;
                    e.excluded = unsuitableByName (f.getFullPathName().toLowerCase().replaceCharacter ('\\', '/'));
                    e.category = categoryFromName (e.name.toLowerCase());
                    if (e.category.isEmpty()) e.category = categoryFromName (e.folder.toLowerCase());
                    if (e.loop && e.category == categories()[0]) {}            // a "kick loop" stays kick
                    if (e.loop && e.category.isEmpty()) {}
                    found.push_back (std::move (e));
                    if (found.size() % 500 == 0)
                    {
                        std::lock_guard<std::mutex> l (lock);
                        if (found.size() > entries.size()) { entries = found; ++versionCounter; }
                    }
                }
            }
        }
        if (threadShouldExit()) return;
        if (restart) continue;
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
        { std::lock_guard<std::mutex> l (lock); entries = found; ++versionCounter; }

        // ---- phase 2: audio analysis of new files
        phase = 2;
        std::vector<size_t> todo;
        for (size_t i = 0; i < found.size(); ++i) if (! found[i].analysed && ! found[i].excluded) todo.push_back (i);
        total = (int) todo.size();
        int sinceSave = 0;
        for (auto i : todo)
        {
            if (threadShouldExit() || restart) break;
            LibEntry e;
            { std::lock_guard<std::mutex> l (lock); if (i >= entries.size()) break; e = entries[i]; }
            analyseFile (e, formats);
            {
                std::lock_guard<std::mutex> l (lock);
                if (i < entries.size() && entries[i].path == e.path) { e.favourite = entries[i].favourite; entries[i] = e; }
            }
            ++done;
            if (done % 50 == 0) ++versionCounter;
            if (++sinceSave > 2000) { save(); sinceSave = 0; }
        }
        ++versionCounter;
        save();
        if (! restart) break;
    }
    phase = 0;
}

void SampleLibrary::load()
{
    auto xml = juce::XmlDocument::parse (indexFile());
    if (xml == nullptr) return;
    std::lock_guard<std::mutex> l (lock);
    for (auto* f : xml->getChildWithTagNameIterator ("FOLDER")) folders.add (f->getStringAttribute ("path"));
    for (auto* s : xml->getChildWithTagNameIterator ("S"))
    {
        LibEntry e;
        e.path = s->getStringAttribute ("p"); e.name = juce::File (e.path).getFileNameWithoutExtension();
        e.folder = juce::File (e.path).getParentDirectory().getFileName();
        e.category = s->getStringAttribute ("c"); e.loop = s->getBoolAttribute ("l");
        e.analysed = s->getBoolAttribute ("a"); e.favourite = s->getBoolAttribute ("f");
        e.duration = (float) s->getDoubleAttribute ("d"); e.bpm = (float) s->getDoubleAttribute ("b");
        e.key = s->getIntAttribute ("k", -1); e.minor = s->getBoolAttribute ("m");
        e.brightness = (float) s->getDoubleAttribute ("br");
        e.excluded = s->getBoolAttribute ("x");
        e.modTime = s->getStringAttribute ("t").getLargeIntValue();
        entries.push_back (std::move (e));
    }
    ++versionCounter;
}

void SampleLibrary::save() const
{
    juce::XmlElement root ("ECHOFORM_SAMPLES");
    std::lock_guard<std::mutex> l (lock);
    for (auto& f : folders) root.createNewChildElement ("FOLDER")->setAttribute ("path", f);
    for (auto& e : entries)
    {
        auto* s = root.createNewChildElement ("S");
        s->setAttribute ("p", e.path); s->setAttribute ("c", e.category); s->setAttribute ("l", e.loop);
        s->setAttribute ("a", e.analysed); s->setAttribute ("f", e.favourite); s->setAttribute ("d", e.duration);
        s->setAttribute ("b", e.bpm); s->setAttribute ("k", e.key); s->setAttribute ("m", e.minor);
        s->setAttribute ("br", e.brightness); s->setAttribute ("t", juce::String (e.modTime));
        if (e.excluded) s->setAttribute ("x", true);
    }
    root.writeTo (indexFile());
}
} // namespace ef
