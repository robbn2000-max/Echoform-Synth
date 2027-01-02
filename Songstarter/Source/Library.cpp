#include "Library.h"
#include "../../Source/PresetLibrary.h"

namespace st
{
const std::vector<Group>& soundGroups()
{
    static const std::vector<Group> g { { "Drums", { Role::drums, Role::kick, Role::snare, Role::hat, Role::percussion } }, { "Bass", { Role::bass } }, { "Synthesizer", { Role::lead, Role::chords, Role::other } }, { "Flächen", { Role::pad } }, { "Tasten", { Role::piano } }, { "Gitarre", { Role::guitar } }, { "Stimme", { Role::vocal } }, { "FX", { Role::fx } } }; return g;
}
static const std::pair<const char*, const char*> kGenreWords[] {
    { "Trap", "trap|flint|atlanta|memphis|plugg|rage" }, { "Drill", "drill" }, { "Boom Bap", "boom bap|boombap|boom-bap|golden era|90s hip|dusty|mpc|vinyl" }, { "Rap", "rap|hip hop|hip-hop|hiphop|type beat|west coast|east coast|toronto" }, { "Lo-Fi", "lo-fi|lofi|lo fi|chill" },
    { "R&B", "r&b|rnb|neo soul|soul" }, { "Metal", "metal|djent|doom|hardcore" }, { "Rock", "rock|punk|grunge|indie|garage band" }, { "Synthwave", "synthwave|80's|80s|retro wave|outrun|neon" }, { "Funk & Jazz", "funk|jazz|disco|blues|gospel" },
    { "Pop", "pop|k-pop" }, { "House", "house|amapiano|garage|ukg" }, { "Techno", "techno|trance|acid|rave" }, { "Bass Music", "dubstep|drum and bass|dnb|d&b|jungle|bass music|neuro|riddim|breakbeat" }, { "Afro & Latin", "afro|latin|reggaeton|dancehall|dembow|salsa|brazil|caribbean|reggae" }, { "Cinematic", "cinematic|score|film|trailer|orchestra|dystopian|sci-fi|scifi|game|horror" }, { "Ambient", "ambient|ambience|drone|texture|meditat" } };
const juce::StringArray& allGenres() { static const juce::StringArray a = [] { juce::StringArray x; for (auto& q : kGenreWords) x.add (T (q.first)); return x; }(); return a; }
juce::StringArray genresFromText (const juce::String& t)
{
    juce::String low (" "); for (auto p = t.getCharPointer(); ! p.isEmpty();) { const auto c = juce::CharacterFunctions::toLowerCase (p.getAndAdvance()); low << (c == '_' || c == '/' || c == '\\' || c == '(' || c == ')' ? juce::String (" ") : juce::String::charToString (c)); } low << " ";
    juce::StringArray r; for (auto& q : kGenreWords) { juce::StringArray w; w.addTokens (q.second, "|", ""); for (auto& x : w) if (low.contains (" " + x + " ") || (x.length() > 4 && low.contains (x))) { r.add (T (q.first)); break; } }
    if ((r.contains ("Trap") || r.contains ("Drill") || r.contains ("Boom Bap")) && ! r.contains ("Rap")) r.add ("Rap"); return r;
}

Item Library::describe (const juce::File& f)
{
    Item i; i.file = f; i.id = f.getFullPathName(); const auto h = hintsFromName (f.getFileName()); i.role = h.role; i.bpm = h.bpm; i.key = h.key; i.loop = h.loop || (h.bpm > 0 && ! h.oneShot); i.song = h.songstarter;
    // .../packs/<name of the pack>/...
    juce::StringArray parts; parts.addTokens (f.getParentDirectory().getFullPathName(), "/\\", ""); const int at = parts.indexOf ("packs"); i.pack = at >= 0 && at + 1 < parts.size() ? parts[at + 1] : f.getParentDirectory().getFileName();
    if (i.role == Role::other) { const auto d = hintsFromName (f.getParentDirectory().getFileName() + "_x"); if (d.role != Role::mix && d.role != Role::drums) i.role = d.role; else if (at < 0 || f.getParentDirectory().getFileName() != i.pack) i.role = d.role; }
    i.name = shortName (f); i.genres = genresFromText (i.pack + " " + i.name); i.haystack = (i.name + " " + f.getFileNameWithoutExtension() + " " + i.pack + " " + roleName (i.role) + " " + i.genres.joinIntoString (" ") + " " + i.key.text()).toLowerCase(); return i;
}

juce::String Library::shortName (const juce::File& f)
{
    juce::StringArray w, o; w.addTokens (f.getFileNameWithoutExtension(), "_ ", ""); w.removeEmptyStrings(); const int n = w.size(); int tempo = -1; for (int i = 0; i < n; ++i) if (w[i].containsOnly ("0123456789") && w[i].getIntValue() >= 55 && w[i].getIntValue() <= 220 && w[i].length() <= 3) { tempo = i; break; }
    for (int i = 0; i < n; ++i) { const auto& t = w[i]; const auto l = t.toLowerCase(); if (i == tempo || l == "bpm" || l.endsWith ("bpm") || l == "songstarter") continue; if (tempo > 0 && tempo < 4 && i < tempo) continue; if (i == n - 1 && Key::fromText (t).known() && (t.length() > 1 || juce::CharacterFunctions::isUpperCase (t[0]))) continue; if (i == 0 && t.toUpperCase() == t && t.length() < 9 && n > 3) continue; o.add (t); }
    auto s = o.joinIntoString (" ").trim(); return s.isEmpty() ? f.getFileNameWithoutExtension() : s.substring (0, 1).toUpperCase() + s.substring (1);
}
juce::File Library::folder() { return Processor::presetFolder().getParentDirectory(); }
static juce::File settingsFile() { return Library::folder().getChildFile ("library.json"); }
Library::Library() : juce::Thread ("library") { load(); rescan(); }
Library::~Library() { stopThread (10000); }
void Library::load() { const auto v = juce::JSON::parse (settingsFile().loadFileAsString()); const juce::ScopedLock l (lock); if (auto* a = v["sources"].getArray()) for (auto& x : *a) roots.addIfNotAlreadyThere (x.toString()); if (auto* a = v["favourites"].getArray()) for (auto& x : *a) stars.addIfNotAlreadyThere (x.toString()); }
void Library::save() const { auto* o = new juce::DynamicObject(); juce::var v (o); { const juce::ScopedLock l (lock); o->setProperty ("sources", juce::var (roots)); o->setProperty ("favourites", juce::var (stars)); } folder().createDirectory(); settingsFile().replaceWithText (juce::JSON::toString (v)); }
void Library::addSource (const juce::File& f) { { const juce::ScopedLock l (lock); roots.addIfNotAlreadyThere (f.getFullPathName()); } save(); rescan(); }
void Library::removeSource (const juce::String& s) { { const juce::ScopedLock l (lock); roots.removeString (s); } save(); rescan(); }
void Library::toggleFavourite (const juce::String& id) { { const juce::ScopedLock l (lock); if (stars.contains (id)) stars.removeString (id); else stars.add (id); } save(); sendChangeMessage(); }
void Library::rescan() { stopThread (10000); startThread (juce::Thread::Priority::low); }

void Library::run()
{
    auto out = std::make_shared<std::vector<Item>>();
    for (const auto& e : juce::RangedDirectoryIterator (Processor::presetFolder(), true, "*.songstarter", juce::File::findFiles))
    {
        if (threadShouldExit()) return; PresetMeta m; if (! Processor::readMeta (e.getFile(), m)) continue; Item i; i.kind = Item::preset; i.file = e.getFile(); i.id = i.file.getFullPathName(); i.name = m.name.isEmpty() ? i.file.getFileNameWithoutExtension() : m.name; i.song = m.section != "instrument"; i.bpm = m.bpm; i.key = m.key; i.slots = m.slots; i.role = roleFromId (m.category); i.pack = "Eigene"; if (m.genre.isNotEmpty()) i.genres.add (m.genre);
        i.haystack = (i.name + " " + m.genre + " " + m.category + " " + m.tags.joinIntoString (" ")).toLowerCase(); out->push_back (std::move (i));
    }
    std::set<juce::String> seen; auto take = [&] (const juce::File& f) { if (f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg") && ! f.getFileName().startsWith ("._") && seen.insert (f.getFullPathName()).second) out->push_back (describe (f)); };
    juce::StringArray from = sources(); const auto own = folder().getChildFile ("collection.txt"); if (own.existsAsFile()) from.addIfNotAlreadyThere (own.getFullPathName());
    for (auto& s : from)
    {
        const juce::File f (s); if (f.existsAsFile()) { juce::StringArray lines; f.readLines (lines); for (auto& l : lines) { if (threadShouldExit()) return; if (l.trim().isNotEmpty() && juce::File::isAbsolutePath (l.trim())) take (juce::File (l.trim())); } }
        else for (const auto& e : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles)) { if (threadShouldExit()) return; take (e.getFile()); }
    }
    juce::SharedResourcePointer<ef::PresetLibrary> cell; int n = 0;
    for (auto& p : cell->all())
    {
        const int at = n++; if (! p.isFactory()) continue; const auto& c = p.category; const bool drum = c == "Kick" || c == "Snare" || c == "Clap" || c == "Hi-Hat" || c == "Percussion" || c == "Becken", low = c == "808"; if (! drum && ! low) continue;
        Item i; i.kind = Item::cell; i.cellIndex = at; i.id = p.id; i.name = p.name; i.pack = "CELL"; i.loop = false; i.role = c == "Kick" ? Role::kick : c == "Snare" || c == "Clap" ? Role::snare : c == "Hi-Hat" ? Role::hat : low ? Role::bass : Role::percussion; for (auto& g : p.genres) i.genres.addIfNotAlreadyThere (g == "Hip-Hop" ? "Rap" : g); i.haystack = (p.haystack + " cell one shot").toLowerCase(); out->push_back (std::move (i));
    }
    std::stable_sort (out->begin(), out->end(), [] (const Item& a, const Item& b) { return a.kind != b.kind ? a.kind < b.kind : a.name.compareNatural (b.name) < 0; });
    { const juce::ScopedLock l (lock); list = out; } sendChangeMessage();
}

// ---------------------------------------------------------------------------------------------------------------- variations
void vary (Processor& p, int s, float amount, juce::Random& r)
{
    const auto& i = p.slot (s); if (! i.used()) return; auto& q = p.params; const float a = juce::jlimit (0.0f, 1.0f, amount); auto f = [&] { return r.nextFloat(); }; auto both = [&] { return r.nextFloat() * 2 - 1; }; auto chance = [&] (float x) { return f() < x; };
    for (int k : { pTune, pFine, pFormant, pRebuild, pCharacter, pUnison, pSub, pBright, pBody, pNoise, pStroke, pSmear, pAttack, pLength, pPunch, pRing, pDrive, pCrush, pComp, pLow, pHigh, pTrem, pReverse, pDelay, pReverb }) q.set (s, k, def (k).def);      // from the recording, not on top of the last variation
    if (isDrum (i.role))
    {
        // an acoustic recording stays one: tuning, length, punch and room do the work, saturation only warms
        q.set (s, pTune, std::round (both() * 5 * a * 2) / 2); q.set (s, pTape, 1);      // like a record: stretching the pitch of a drum sounds artificial
        if (chance (0.6f)) q.set (s, pLength, 1 - f() * 0.5f * a); q.set (s, pPunch, (0.05f + 0.25f * f()) * a * (chance (0.8f) ? 1.0f : -1.0f)); q.set (s, pRing, (both() * 0.22f - 0.03f) * a); q.set (s, pDriveType, 0); if (chance (0.6f)) q.set (s, pDrive, 0.18f * f() * a);
        q.set (s, pLow, both() * 2.5f * a); q.set (s, pHigh, both() * 2.5f * a); if (chance (0.5f)) q.set (s, pComp, f() * 0.15f * a); if (chance (0.3f)) q.set (s, pReverb, 0.12f * f() * a); if (i.role == Role::hat && chance (0.3f * a)) q.set (s, pTrem, 0.3f * f()); if (i.role == Role::percussion && chance (0.25f * a)) q.set (s, pReverse, 1);
    }
    else if (i.role == Role::bass || i.role == Role::lead)
    {
        // one voice: rebuilt with its glides, that holds even far from the recording
        if (chance (0.85f)) q.set (s, pRebuild, (0.25f + 0.75f * f()) * a); q.set (s, pWave, (float) r.nextInt (5)); q.set (s, pCharacter, 0.3f + 0.6f * f()); q.set (s, pBright, both() * 0.5f * a); q.set (s, pBody, both() * 3 * a); q.set (s, pNoise, juce::jmin (0.25f, both() * 0.6f) * a); q.set (s, pDriveType, 0);
        if (i.role == Role::bass) { if (chance (0.5f)) q.set (s, pSub, 0.5f * f() * a); q.set (s, pDrive, 0.3f * f() * a); }
        else { if (chance (0.6f)) q.set (s, pUnison, f() * 0.7f * a); q.set (s, pStroke, juce::jmin (0.2f, both() * 0.5f) * a); if (chance (0.35f * a)) q.set (s, pTrem, 0.15f + 0.35f * f()); if (chance (0.4f)) q.set (s, pDrive, 0.15f * f() * a); if (chance (0.5f)) q.set (s, pReverb, 0.25f * f() * a); }
    }
    else
    {
        // Several notes at once stay the recording. Oscillators next to it cancel overtones, moved resonances and smearing colour it:
        // measured against the original that is 1 to 2 dB of narrow peaks and 3 to 4 dB of flicker, heard as a speakerphone. Broad tone, movement and room stay near 0.7 and 0.8 dB
        for (int k : { pFilter, pCutoff, pReso, pWidth, pTremType, pTremDiv, pDelayType, pReverbType, pReverbSize }) q.set (s, k, def (k).def); q.set (s, pDriveType, 0);
        switch (r.nextInt (3))
        {
            case 0: q.set (s, pHigh, -(1.5f + 3 * f()) * a); q.set (s, pLow, (0.5f + 1.5f * f()) * a); q.set (s, pDrive, (0.08f + 0.14f * f()) * a); break;      // warm
            case 1: q.set (s, pHigh, (1.5f + 2.5f * f()) * a); q.set (s, pLow, -f() * a); if (chance (0.5f)) q.set (s, pDrive, 0.08f * a); break;               // open
            default: q.set (s, pFilter, 1); q.set (s, pCutoff, 12000 - (4500 + 2000 * f()) * a); q.set (s, pReso, 0); q.set (s, pLow, f() * a); break;              // muted
        }
        // fast runs pile up in echoes and long rooms
        const auto& h = i.source->info.hits; size_t most = 0; for (size_t x = 0, y = 0; y < h.size(); ++y) { while (h[y].time - h[x].time > 1) ++x; most = std::max (most, y - x + 1); } const bool busy = most > 4; static const int kinds[] { 0, 1, 2, 3, 3, 4, 4 }; const int move = kinds[r.nextInt (busy ? 5 : 7)];
        if (move == 1 || move == 2) { static const int div[] { 4, 7, 7, 9 }; q.set (s, pTrem, (0.15f + 0.2f * f()) * a); q.set (s, pTremType, (float) (move - 1)); q.set (s, pTremDiv, (float) div[r.nextInt (4)]); }
        if (move == 3) q.set (s, pWidth, (0.25f + 0.35f * f()) * a); if (move == 4) { q.set (s, pDelay, (0.08f + 0.14f * f()) * a); q.set (s, pDelayType, 1); }
        if (chance (0.6f)) { q.set (s, pReverb, (busy ? 0.1f : 0.22f) * (0.4f + 0.6f * f()) * a); q.set (s, pReverbType, chance (0.5f) ? 1.0f : 3.0f); }
        if (i.role == Role::fx && chance (0.3f * a)) q.set (s, pReverse, 1);
    }
}

bool varyRhythm (Processor& p, int s, int style, float amount, juce::Random& r)
{
    const auto& i = p.slot (s); if (! i.used() || ! isDrum (i.role)) return false; if (style < 0) { p.groove[s].seed = r.nextInt64() | 1; return playGroove (p, s); } if (! rhythmFits (*i.source, i.role, style)) return false;
    p.groove[s].seed = 0; p.diced[s] = newRhythm (*i.source, i.role, style, amount, r); p.setPattern (s, p.diced[s]); return true;
}
bool playGroove (Processor& p, int s)
{
    const auto& i = p.slot (s); const auto& g = p.groove[s]; if (! i.used() || ! isDrum (i.role) || g.seed == 0) return false; Pattern n;
    if (i.source->info.isLoop && i.source->info.hits.size() > 1) n = grooveOf (*i.source, i.role, g);
    else
    {
        // a single sound has no rhythm of its own: one of the built-in ones, thinned out or filled up
        juce::Random r (g.seed); r.nextInt64(); std::vector<const Beat*> v; for (auto& b : beats()) if (b.role == i.role || (i.role == Role::percussion && b.role == Role::hat)) v.push_back (&b); if (v.empty()) return false; n = patternOf (*v[(size_t) r.nextInt ((int) v.size())]); auto has = [&] (double b) { for (auto& q : n.steps) if (std::abs (q.beat - b) < 0.05) return true; return false; };
        std::vector<Step> keep; for (auto q : n.steps) { const float x = r.nextFloat(); if (g.density < 0.45f && std::fmod (q.beat, 1.0) > 0.01 && x > g.density * 2) continue; if (g.density < 0.4f) q.repeats = 1; keep.push_back (q); } n.steps = keep;
        for (double b = 0; b < n.beats; b += 0.25) { const float x = r.nextFloat(); if (x < (g.density - 0.5f) * 0.8f && ! has (b)) { Step q; q.beat = b; q.velocity = 0.45f; n.steps.push_back (q); } } std::sort (n.steps.begin(), n.steps.end(), [] (const Step& a, const Step& b) { return a.beat < b.beat; });
    }
    p.diced[s] = n; p.setPattern (s, n); return true;
}

const std::vector<Beat>& beats()
{
    static const std::vector<Beat> b {
        { "Kick: Boom Bap", Role::kick, 8, "9.....7..69.....9......7.69...6." }, { "Kick: Trap", Role::kick, 8, "9......8..9.....9..8......9..7.." }, { "Kick: Drill", Role::kick, 8, "9.....8...7.....9..7....8.....7." }, { "Kick: Viertel", Role::kick, 4, "9...9...9...9..." }, { "Kick: Synthwave", Role::kick, 4, "9.......9.7....." },
        { "Snare: 2 und 4", Role::snare, 4, "....9.......9..." }, { "Snare: Trap (auf 3)", Role::snare, 4, "........9......." }, { "Snare: Drill", Role::snare, 8, "......9.......9.......9......9.." }, { "Snare: mit Ghost Notes", Role::snare, 4, "....9..3.2..9.3." },
        { "Hi-Hat: Achtel", Role::hat, 4, "8.5.8.5.8.5.8.5." }, { "Hi-Hat: Sechzehntel", Role::hat, 4, "8354835483548354" }, { "Hi-Hat: Offbeat", Role::hat, 4, "..8...8...8...8." }, { "Hi-Hat: Trap mit Rolls", Role::hat, 8, "8.6.8.6.8.r.8.6.8.6.8.68R.8.6.r." }, { "Hi-Hat: Drill", Role::hat, 8, "8..6..8...8..6..8..6..8.r.8..R.." },
        { "Percussion: Synkopen", Role::percussion, 4, "...7..5....7.5.." } }; return b;
}
Pattern patternOf (const Beat& b)
{
    Pattern p; p.on = true; p.beats = b.beats; for (int i = 0; b.steps[i] != 0; ++i) { const char c = b.steps[i]; if (c == '.') continue; Step s; s.beat = i * 0.25; s.velocity = c == 'r' || c == 'R' ? 0.65f : (float) (c - '0') / 9.0f * 0.95f; s.repeats = c == 'r' ? 3 : c == 'R' ? 4 : 1; p.steps.push_back (s); } return p;
}
} // namespace st
