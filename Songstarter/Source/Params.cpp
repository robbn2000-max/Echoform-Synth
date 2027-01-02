#include "Params.h"

namespace st
{
static const char* const kDivs = "1/1|1/2|1/2.|1/2T|1/4|1/4.|1/4T|1/8|1/8.|1/8T|1/16|1/16.|1/16T|1/32";
static const Def kDefs[kSlotParams] {
    { "on", "An", Def::toggle, 0, 1, 1, 0, nullptr, "", false, "Slot an oder aus." },
    { "solo", "Solo", Def::toggle, 0, 1, 0, 0, nullptr, "", false, "Nur dieser Slot." },
    { "follow", "Mitlaufen", Def::toggle, 0, 1, 1, 0, nullptr, "", false, "Läuft ohne MIDI mit dem Song mit, immer auf der Eins. Aus: spielt nur, was die MIDI-Spur vorgibt." },
    { "play", "Tasten spielen", Def::choice, 0, 2, 0, 0, "Loop|Einzelne Schläge|Instrument", "", false, "Loop: Taste startet den Loop, C3 in Originallage. Einzelne Schläge: ab C1 ein Schlag pro Taste. Instrument: ein Klang über die Tastatur." },
    { "level", "Pegel", Def::number, -48, 12, 0, 0, nullptr, "dB", false, "" },
    { "pan", "Pan", Def::number, -1, 1, 0, 0, nullptr, "pan", false, "" },
    { "vel", "Dynamik", Def::number, 0, 1, 0.6f, 0, nullptr, "%", false, "Wie stark der Anschlag die Lautstärke bestimmt." },
    { "tune", "Tonhöhe", Def::number, -24, 24, 0, 0, nullptr, "st", true, "Halbtöne, zusätzlich zur Anpassung an die Tonart." },
    { "fine", "Fein", Def::number, -100, 100, 0, 0, nullptr, "ct", true, "" },
    { "formant", "Formant", Def::number, -12, 12, 0, 0, nullptr, "st", true, "Verschiebt die Resonanzen, die Tonhöhe bleibt." },
    { "keepform", "Formant halten", Def::toggle, 0, 1, 0, 0, nullptr, "", true, "Stimmen und Gitarren behalten beim Transponieren ihre natürliche Größe." },
    { "tape", "Wie Schallplatte", Def::toggle, 0, 1, 1, 0, nullptr, "", true, "Drums: höher heißt auch kürzer, wie auf einer Schallplatte oder einem alten Sampler." },
    { "speed", "Tempo", Def::choice, 0, 2, 1, 0, "Halb|Normal|Doppelt", "", true, "" },
    { "reverse", "Rückwärts", Def::toggle, 0, 1, 0, 0, nullptr, "", true, "" },
    { "keyfollow", "Tonart folgen", Def::toggle, 0, 1, 1, 0, nullptr, "", true, "Bringt den Slot in die Tonart des Songs." },
    { "quant", "Raster", Def::number, 0, 1, 0, 0, nullptr, "%", true, "Zieht die Schläge auf das Raster. 0 % lässt das Timing der Aufnahme." },
    { "swing", "Swing", Def::number, 0, 1, 0, 0, nullptr, "%", true, "" },
    { "rebuild", "Nachbau", Def::number, 0, 1, 0, 0, nullptr, "%", true, "Blendet von der Aufnahme zu Oszillatoren, die dieselben Noten spielen." },
    { "wave", "Wellenform", Def::choice, 0, 9, 2, 0, "Sinus|Dreieck|Säge|Rechteck|Puls|Orgel|Hohl|Glas|Metall|Stimme", "", true, "" },
    { "char", "Charakter", Def::number, 0, 1, 0.5f, 0, nullptr, "%", true, "0 %: reine Wellenform. 100 %: die Obertöne der Aufnahme." },
    { "oct", "Oktave", Def::choice, 0, 4, 2, 0, "-2|-1|0|+1|+2", "", true, "" },
    { "unison", "Unison", Def::number, 0, 1, 0, 0, nullptr, "%", true, "Verstimmte Kopien, breit im Stereobild." },
    { "sub", "Sub", Def::number, 0, 1, 0, 0, nullptr, "%", true, "Sinus eine Oktave unter dem tiefsten Ton." },
    { "bright", "Helligkeit", Def::number, -1, 1, 0, 0, nullptr, "+-%", true, "" },
    { "body", "Körper", Def::number, -12, 12, 0, 0, nullptr, "st", true, "Größer oder kleiner klingen, bei gleicher Tonhöhe." },
    { "noise", "Luft", Def::number, -1, 1, 0, 0, nullptr, "+-%", true, "Atem, Bogen und Knistern leiser oder lauter." },
    { "stroke", "Anschlag", Def::number, -1, 1, 0, 0, nullptr, "+-%", true, "Anschläge der Aufnahme weicher oder härter." },
    { "smear", "Verwischen", Def::number, 0, 1, 0, 0, nullptr, "%", true, "Töne fließen ineinander, bis zur stehenden Fläche." },
    { "attack", "Attack", Def::number, 0, 500, 0, 60, nullptr, "ms", false, "" },
    { "length", "Länge", Def::number, 0, 1, 1, 0, nullptr, "%", false, "Kürzt jeden Schlag." },
    { "punch", "Punch", Def::number, -1, 1, 0, 0, nullptr, "+-%", false, "Transienten weicher oder härter." },
    { "ring", "Raumanteil", Def::number, -1, 1, 0, 0, nullptr, "+-%", false, "Ausklang und Raum der Aufnahme leiser oder lauter." },
    { "filter", "Filter", Def::choice, 0, 3, 0, 0, "Aus|Tiefpass|Hochpass|Bandpass", "", false, "" },
    { "cutoff", "Cutoff", Def::number, 20, 20000, 20000, 900, nullptr, "Hz", false, "" },
    { "reso", "Resonanz", Def::number, 0, 1, 0.1f, 0, nullptr, "%", false, "" },
    { "drive", "Sättigung", Def::number, 0, 1, 0, 0, nullptr, "%", false, "" },
    { "drvtype", "Art", Def::choice, 0, 5, 1, 0, "Warm|Röhre|Crunch|High-Gain|Fuzz|Falter", "", false, "" },
    { "crush", "Lo-Fi", Def::number, 0, 1, 0, 0, nullptr, "%", false, "Alter Sampler: weniger Bits und Abtastrate." },
    { "comp", "Kompressor", Def::number, 0, 1, 0, 0, nullptr, "%", false, "" },
    { "low", "Bass", Def::number, -12, 12, 0, 0, nullptr, "dB", false, "" },
    { "high", "Höhen", Def::number, -12, 12, 0, 0, nullptr, "dB", false, "" },
    { "width", "Breite", Def::number, 0, 1, 0, 0, nullptr, "%", false, "Verbreitert, ohne Echos und monotauglich." },
    { "trem", "Tremolo", Def::number, 0, 1, 0, 0, nullptr, "%", false, "" },
    { "tremtype", "Tremolo-Art", Def::choice, 0, 2, 0, 0, "Tremolo|Auto-Pan|Zerhacker", "", false, "" },
    { "tremdiv", "Tremolo-Wert", Def::choice, 0, 13, 10, 0, kDivs, "", false, "" },
    { "stutter", "Stutter", Def::choice, 0, 5, 0, 0, "Aus|1/8|1/16|1/16T|1/32|1/64", "", false, "Wiederholt das erste Stück des eingestellten Bereichs." },
    { "stutpart", "Stutter-Anteil", Def::number, 0, 1, 0.25f, 0, nullptr, "%", false, "Der letzte Teil jedes Taktes, in dem gestottert wird." },
    { "delay", "Delay", Def::number, 0, 1, 0, 0, nullptr, "%", false, "" },
    { "deldiv", "Delay-Wert", Def::choice, 0, 13, 8, 0, kDivs, "", false, "" },
    { "deltype", "Delay-Art", Def::choice, 0, 3, 1, 0, "Digital|Bandecho|Dunkel|Telefon", "", false, "" },
    { "reverb", "Hall", Def::number, 0, 1, 0, 0, nullptr, "%", false, "" },
    { "revtype", "Hall-Art", Def::choice, 0, 5, 3, 0, "Klassik|Raum|Halle|Platte|Feder|Schimmer", "", false, "" },
    { "revsize", "Hallgröße", Def::number, 0, 1, 0.5f, 0, nullptr, "%", false, "" },
    { "duckby", "Platz für", Def::choice, 0, 18, 0, 0, "Aus|Kick|Kick und Snare|Slot 1|Slot 2|Slot 3|Slot 4|Slot 5|Slot 6|Slot 7|Slot 8|Slot 9|Slot 10|Slot 11|Slot 12|Slot 13|Slot 14|Slot 15|Slot 16", "", false, "Sidechain: dieser Slot weicht aus, sobald die gewählten Schläge kommen." },
    { "duck", "Sidechain", Def::number, 0, 1, 0.6f, 0, nullptr, "%", false, "Wie weit der Slot ausweicht." },
    { "duckrel", "Rückkehr", Def::number, 30, 800, 160, 180, nullptr, "ms", false, "" } };
const Def& def (int p) { return kDefs[p]; }
juce::String paramId (int slot, int p) { return "s" + juce::String (slot + 1) + "_" + kDefs[p].id; }

juce::StringArray Def::list() const { juce::StringArray a; if (choices != nullptr) a.addTokens (T (choices), "|", ""); return a; }
juce::String Def::text (float v) const
{
    if (kind == toggle) return v > 0.5f ? "An" : "Aus"; if (kind == choice) return list()[juce::roundToInt (v)]; const juce::String u (unit); auto comma = [] (float x, int d) { return juce::String (x, d).replaceCharacter ('.', ','); };
    if (u == "%") return juce::String (juce::roundToInt (v * 100)) + " %"; if (u == "+-%") { const int i = juce::roundToInt (v * 100); return (i > 0 ? "+" : "") + juce::String (i) + " %"; }
    if (u == "pan") { const int i = juce::roundToInt (v * 100); return i == 0 ? juce::String ("Mitte") : (i < 0 ? "L " : "R ") + juce::String (std::abs (i)); }
    if (u == "Hz") return v >= 1000 ? comma (v / 1000, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; if (u == "ms") return juce::String (juce::roundToInt (v)) + " ms"; if (u == "ct") return juce::String (juce::roundToInt (v)) + " ct";
    if (u == "dB") return (v > 0.04f ? "+" : "") + comma (v, 1) + " dB"; if (u == "st") return (v > 0.04f ? "+" : "") + comma (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " HT"; return comma (v, 2);
}

juce::AudioProcessorValueTreeState::ParameterLayout Params::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l; auto id = [] (const juce::String& s) { return juce::ParameterID { s, 1 }; };
    auto main = std::make_unique<juce::AudioProcessorParameterGroup> ("song", "Song", " | ");
    main->addChild (std::make_unique<juce::AudioParameterFloat> (id ("master"), T ("Lautstärke"), juce::NormalisableRange<float> (-48, 12, 0.1f), 0.0f, juce::AudioParameterFloatAttributes().withLabel ("dB")));
    main->addChild (std::make_unique<juce::AudioParameterChoice> (id ("keyroot"), "Tonart", juce::StringArray { "Original", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    main->addChild (std::make_unique<juce::AudioParameterChoice> (id ("keymode"), "Tongeschlecht", juce::StringArray { "Dur", "Moll" }, 1));
    main->addChild (std::make_unique<juce::AudioParameterBool> (id ("keyauto"), "Tonart automatisch", false));
    main->addChild (std::make_unique<juce::AudioParameterInt> (id ("transpose"), "Transponieren", -12, 12, 0));
    main->addChild (std::make_unique<juce::AudioParameterBool> (id ("limiter"), "Limiter", true));
    l.add (std::move (main));
    for (int s = 0; s < kSlots; ++s)
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> ("slot" + juce::String (s + 1), "Slot " + juce::String (s + 1), " | ");
        for (int p = 0; p < kSlotParams; ++p)
        {
            const auto& d = kDefs[p]; const auto name = "S" + juce::String (s + 1) + " " + T (d.name);
            if (d.kind == Def::toggle) g->addChild (std::make_unique<juce::AudioParameterBool> (id (paramId (s, p)), name, d.def > 0.5f));
            else if (d.kind == Def::choice) g->addChild (std::make_unique<juce::AudioParameterChoice> (id (paramId (s, p)), name, d.list(), (int) d.def));
            else { juce::NormalisableRange<float> r (d.lo, d.hi); if (d.mid > 0) r.setSkewForCentre (d.mid); const Def* q = &d; g->addChild (std::make_unique<juce::AudioParameterFloat> (id (paramId (s, p)), name, r, d.def, juce::AudioParameterFloatAttributes().withStringFromValueFunction ([q] (float v, int) { return q->text (v); }).withValueFromStringFunction ([q] (const juce::String& t) { float v = t.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getFloatValue(); const juce::String u (q->unit); if (u.contains ("%")) v /= 100; if (u == "pan") v = t.containsIgnoreCase ("L") ? -std::abs (v) / 100 : v / 100; if (t.containsIgnoreCase ("k")) v *= 1000; return v; }))); }
        }
        l.add (std::move (g));
    }
    return l;
}

Params::Params (juce::AudioProcessor& p) : state (p, nullptr, "params", layout())
{
    for (int s = 0; s < kSlots; ++s) for (int i = 0; i < kSlotParams; ++i) slots[s][i] = state.getRawParameterValue (paramId (s, i));
    master = state.getRawParameterValue ("master"); keyRoot = state.getRawParameterValue ("keyroot"); keyMode = state.getRawParameterValue ("keymode"); keyAuto = state.getRawParameterValue ("keyauto"); transpose = state.getRawParameterValue ("transpose"); limiter = state.getRawParameterValue ("limiter"); clockMode = nullptr;
}
void Params::set (int s, int p, float v) { auto* q = state.getParameter (paramId (s, p)); const float n = q->convertTo0to1 (v); if (std::abs (n - q->getValue()) > 1e-7f) q->setValueNotifyingHost (n); }
void Params::resetSlot (int s) { for (int p = 0; p < kSlotParams; ++p) set (s, p, kDefs[p].def); }

LiveParams Params::live (int s) const
{
    LiveParams v; auto g = [&] (int p) { return get (s, p); }; auto i = [&] (int p) { return juce::roundToInt (get (s, p)); };
    v.on = g (pOn) > 0.5f; v.solo = g (pSolo) > 0.5f; v.follow = g (pFollow) > 0.5f; v.play = (Play) i (pPlay); v.level = g (pLevel); v.pan = g (pPan); v.velocity = g (pVel); v.attack = g (pAttack); v.length = g (pLength);
    v.filter = i (pFilter); v.cutoff = g (pCutoff); v.reso = g (pReso); v.stutter = i (pStutter); v.stutterPart = g (pStutPart); v.duckBy = i (pDuckBy); v.duck = g (pDuck); v.duckRelease = g (pDuckRel);
    auto& f = v.fx; f.master = 0; f.chorusMix = 0; f.trnAtk = g (pPunch); f.trnSus = g (pRing); f.width = g (pWidth);
    const float dr = g (pDrive); f.drvOn = dr > 0.001f; f.drvType = i (pDriveType); f.drvGain = dr * 0.85f; f.drvMix = std::min (1.0f, dr * 3.0f); f.drvCab = 0; f.drvLevel = 0;
    const float lo = g (pCrush); f.lofOn = lo > 0.001f; f.lofBits = lo * 0.85f; f.lofRate = lo * 0.8f; f.lofWow = 0; f.lofNoise = 0; f.lofTone = 1 - 0.5f * lo;
    const float cp = g (pComp); f.compOn = cp > 0.001f; f.compThr = -6 - 26 * cp; f.compRatio = 2 + 4 * cp; f.compAtk = 12; f.compRel = 110; f.compGain = cp * 10;
    f.eqOn = std::abs (g (pLow)) > 0.05f || std::abs (g (pHigh)) > 0.05f; f.eqLow = g (pLow); f.eqHigh = g (pHigh);
    const float t = g (pTrem); f.trmOn = t > 0.001f; f.trmDepth = t; f.trmType = i (pTremType); f.trmDiv = i (pTremDiv); f.trmSync = true;
    f.delayMix = g (pDelay) * 0.6f; f.delaySync = true; f.delayDiv = i (pDelayDiv); f.delayType = i (pDelayType); f.delayFeedback = 0.38f; f.reverbMix = g (pReverb) * 0.7f; f.reverbType = i (pReverbType); f.reverbSize = g (pReverbSize); f.reverbCut = 160; f.limOn = false; return v;
}
RenderSpec Params::spec (int s) const
{
    RenderSpec r; auto g = [&] (int p) { return get (s, p); }; auto i = [&] (int p) { return juce::roundToInt (get (s, p)); };
    r.semitones = g (pTune) + g (pFine) / 100; r.formant = g (pFormant); r.keepFormants = g (pKeepForm) > 0.5f; r.varispeed = g (pTape) > 0.5f; r.reverse = g (pReverse) > 0.5f; r.speed = i (pSpeed) - 1; r.quantise = g (pQuant); r.swing = g (pSwing);
    auto& c = r.sculpt; c.rebuild = g (pRebuild); c.wave = i (pWave); c.character = g (pCharacter); c.octave = i (pOctave) - 2; c.unison = g (pUnison); c.sub = g (pSub); c.bright = g (pBright); c.body = g (pBody); c.noise = g (pNoise); c.attack = g (pStroke); c.smear = g (pSmear); return r;
}
} // namespace st
