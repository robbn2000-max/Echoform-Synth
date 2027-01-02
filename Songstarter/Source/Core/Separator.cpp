#include "Separator.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace st
{
Clip::Ptr readAudio (const juce::File& f, juce::String& error, double maxSeconds)
{
    juce::AudioFormatManager m; m.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (m.createReaderFor (f)); if (r == nullptr || r->lengthInSamples < 16) { error = T ("Diese Datei kann ich nicht lesen: ") + f.getFileName(); return nullptr; }
    if (r->lengthInSamples / r->sampleRate > maxSeconds) { error = T ("Die Datei ist zu lang (höchstens ") + juce::String ((int) maxSeconds / 60) + T (" Minuten)."); return nullptr; }
    Buffer b (std::min (2, (int) r->numChannels), (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); return new Clip (std::move (b), r->sampleRate, f.getFileNameWithoutExtension());
}
bool writeWav (const juce::File& f, const Buffer& b, double sr, int bits)
{
    f.deleteFile(); f.getParentDirectory().createDirectory(); auto o = std::make_unique<juce::FileOutputStream> (f); if (! o->openedOk()) return false; juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (o.get(), sr, (unsigned) b.getNumChannels(), bits, {}, 0)); if (wr == nullptr) return false; o.release(); return wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
juce::File Separator::home() { auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    d = d.getChildFile ("Application Support");
   #endif
    return d.getChildFile ("Songstarter").getChildFile ("Separator"); }
juce::StringArray Separator::command()
{
    juce::StringArray c; const auto conf = juce::JSON::parse (home().getChildFile ("separator.json")); if (auto* a = conf["command"].getArray()) for (auto& s : *a) c.add (s.toString().replace ("{home}", home().getFullPathName()));
    if (c.isEmpty()) if (const auto f = home().getChildFile ("songstarter-separator"); f.existsAsFile()) c.add (f.getFullPathName());
    return c;
}
// The program may live on another disk. Everything the command names (and what "requires" lists) has to be there before it starts.
juce::String Separator::problem()
{
    auto need = command(); if (need.isEmpty()) return T ("Die Stem Separation ist auf diesem Rechner noch nicht installiert."); const auto conf = juce::JSON::parse (home().getChildFile ("separator.json")); if (auto* a = conf["requires"].getArray()) for (auto& s : *a) need.add (s.toString().replace ("{home}", home().getFullPathName()));
    for (auto p : need)
    {
        if (! p.startsWithChar ('/')) continue; juce::File f (p); if (f.exists()) continue; for (int i = 0; i < 8 && f.isSymbolicLink(); ++i) f = f.getLinkedTarget(); p = f.getFullPathName();
        if (p.startsWith ("/Volumes/")) { const auto disk = p.substring (9).upToFirstOccurrenceOf ("/", false, false); if (! juce::File ("/Volumes/" + disk).isDirectory()) return T ("Die Festplatte „") + disk + T ("“ ist nicht angeschlossen. Ohne sie kann ich den Loop nicht zerlegen."); } return T ("Für die Stem Separation fehlt eine Datei: ") + p;
    }
    return {};
}
juce::File Separator::prepared (const juce::File& loop)
{
    const auto root = juce::JSON::parse (home().getChildFile ("separator.json"))["library"].toString().replace ("{home}", home().getFullPathName()); if (! root.startsWithChar ('/')) return {}; const auto dir = juce::File (root).getChildFile (loop.getFileNameWithoutExtension()); if (! dir.getChildFile ("stems.json").existsAsFile()) return {};
    const auto v = juce::JSON::parse (dir.getChildFile ("stems.json")); const auto* a = v["stems"].getArray(); if (! (bool) v["checked"] || a == nullptr || a->size() < 2) return {}; if (v.hasProperty ("bytes") && (juce::int64) v["bytes"] != loop.getSize()) return {}; return dir;      // another recording of the same name
}
// Drums that could not be told apart come on one track ("Kick und Hi-Hat"). Such a track is handled stroke by stroke like a whole drum loop.
static Role stemRole (const juce::String& name, Role r)
{
    if (! isDrum (r)) return r; const auto n = name.toLowerCase(); auto any = [&] (std::initializer_list<const char*> l) { for (auto* x : l) if (n.contains (x)) return true; return false; };
    return (int) any ({ "kick" }) + (int) any ({ "snare", "clap" }) + (int) any ({ "hat", "becken", "cymbal", "ride", "crash" }) > 1 ? Role::drums : r;
}
std::vector<Stem> Separator::load (const juce::File& dir)
{
    std::vector<Stem> out; const auto v = juce::JSON::parse (dir.getChildFile ("stems.json")); if (auto* a = v["stems"].getArray()) for (auto& s : *a) { juce::String e; const auto f = dir.getChildFile (s["file"].toString()); if (! f.isAChildOf (dir)) return {}; auto c = readAudio (f, e); if (c == nullptr) return {}; Stem q; q.clip = c; q.name = s["name"].toString(); q.role = stemRole (q.name, roleFromId (s["role"].toString())); c->name = q.name;
        if (auto* t = s["shots"].getArray()) for (auto& x : *t) { const auto sf = dir.getChildFile (x["file"].toString()); if (! sf.isAChildOf (dir) || q.shots.size() >= 16) continue; if (auto sc = readAudio (sf, e); sc != nullptr && sc->seconds() < 10) { sc->name = x["type"].toString(); q.shots.push_back (sc); } }      // a broken one is left out
        out.push_back (q); if (out.size() >= 15) break; } return out;
}
std::vector<Stem> Separator::separate (const Clip& clip, juce::String& error, const std::function<bool (float, const juce::String&)>& progress)
{
    std::vector<Stem> out; auto cmd = command(); if (error = problem(); error.isNotEmpty()) return out;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("songstarter-stems", ""); dir.createDirectory(); struct Clean { juce::File d; ~Clean() { d.deleteRecursively(); } } clean { dir };
    if (! writeWav (dir.getChildFile ("input.wav"), clip.audio, clip.sr, 32)) { error = T ("Kein Platz für die Zwischendatei."); return out; }
    cmd.addArray ({ "--input", dir.getChildFile ("input.wav").getFullPathName(), "--output", dir.getFullPathName() }); juce::ChildProcess p; if (! p.start (cmd)) { error = T ("Die Stem Separation startet nicht."); return out; }
    std::string line; juce::StringArray said; bool stop = false;      // stdout and stderr arrive together; bytes are kept until the line is complete, so umlauts stay whole
    auto take = [&] (const std::string& raw) { const auto s = juce::String::fromUTF8 (raw.data(), (int) raw.size()).trim(); if (s.startsWith ("progress ")) { const auto r = s.substring (9).trim(); if (progress && ! progress (r.getFloatValue(), r.fromFirstOccurrenceOf (" ", false, false))) stop = true; } else if (s.isNotEmpty()) said.add (s); };
    for (;;)
    {
        char c[256]; const int n = p.readProcessOutput (c, sizeof (c)); if (n > 0) line.append (c, (size_t) n); else if (! p.isRunning()) break; else juce::Thread::sleep (30);
        for (size_t at; ! stop && (at = line.find ('\n')) != std::string::npos;) { const auto s = line.substr (0, at); line.erase (0, at + 1); take (s); }
        if (n <= 0 && progress && ! progress (-1, {})) stop = true; if (stop) { p.kill(); error = T ("Abgebrochen."); return out; }
    }
    take (line); const auto code = (int) p.getExitCode();
    const auto list = juce::JSON::parse (dir.getChildFile ("stems.json")); auto* a = list["stems"].getArray(); if (code != 0 || a == nullptr)
    {
        home().getChildFile ("letzter-fehler.txt").replaceWithText (cmd.joinIntoString (" ") + "\nCode " + juce::String (code) + "\n\n" + said.joinIntoString ("\n") + "\n"); error = problem(); if (error.isNotEmpty()) return out;
        auto last = said.isEmpty() ? T ("Das Programm startet nicht oder meldet nichts (Code ") + juce::String (code) + ")." : said[said.size() - 1]; if (last.length() > 110) last = last.substring (0, 110) + "..."; error = T ("Die Stem Separation ist fehlgeschlagen: ") + last; return out;
    }      // the disk may have been pulled in between
    for (auto& s : *a) { juce::String e; if (auto c = readAudio (dir.getChildFile (s["file"].toString()), e)) { Stem q; q.clip = c; q.name = s["name"].toString(); q.role = stemRole (q.name, roleFromId (s["role"].toString())); c->name = q.name; out.push_back (q); } }
    if (out.empty()) error = T ("Die Stem Separation hat keine Spuren geliefert."); return out;
}
} // namespace st
