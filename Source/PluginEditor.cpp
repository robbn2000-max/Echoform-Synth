#include "PluginEditor.h"
#include "SampleLibrary.h"
#include "LibraryPage.h"
#include "HostPresets.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{
    // Standalone: alle MIDI-Eingänge automatisch einschalten (auch später eingesteckte Geräte),
    // damit ein angeschlossenes Keyboard sofort spielt. Im Plugin (Cubase) ist das ohne Wirkung.
    void enableStandaloneMidiInputs (juce::Array<juce::MidiDeviceInfo>& known)
    {
        auto* holder = juce::StandalonePluginHolder::getInstance();
        if (holder == nullptr) return;
        auto devices = juce::MidiInput::getAvailableDevices();
        for (auto& d : devices)
            if (! known.contains (d))
            {
                holder->deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
                known.add (d);
            }
        for (int i = known.size(); --i >= 0;)
            if (! devices.contains (known.getReference (i))) known.remove (i);
    }
}

using namespace ef;

namespace
{
const juce::String kAudioWildcard = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";

// Lays out sections in rows; each row stretches its sections to the full width
struct RowLayout
{
    static void layout (juce::Rectangle<int> area, std::initializer_list<std::pair<juce::Component*, int>> items, int gap = 8)
    {
        int total = 0; for (auto& [c, w] : items) total += w;
        const int extra = area.getWidth() - total - gap * ((int) items.size() - 1);
        int x = area.getX();
        for (auto& [c, w] : items)
        {
            const int width = w + (total > 0 ? extra * w / total : 0);
            if (c != nullptr) c->setBounds (x, area.getY(), width, area.getHeight());
            x += width + gap;
        }
    }
};

int sectionWidth (int knobs, int wides = 0) { return knobs * 72 + wides * 108 + 16; }
constexpr int rowH = 122, rowHHeader = 172;

class InfoPanel : public juce::Component
{
public:
    InfoPanel (juce::String t, juce::String b, juce::Colour a, float size = 12.5f) : title (t), body (b), accent (a), textSize (size) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Theme::metalPanel (g, *this, r, Colours::panel);
        Theme::labelPlate (g, { 16.0f, 6.0f, r.getWidth() - 40.0f, 19.0f }, title, accent);
        // the text runs on a small terminal screen built into the console
        auto glass = Theme::crt (g, r.reduced (6).withTrimmedTop (22).withTrimmedBottom (0));
        g.setColour (juce::Colour (0xffd9f3ee)); g.setFont (juce::FontOptions (textSize));
        g.drawFittedText (body, glass.toNearestInt().reduced (9, 6), juce::Justification::topLeft, 24, 1.0f);
        Theme::crtOverlay (g, glass);
    }
    juce::String title, body; juce::Colour accent; float textSize;
};

class LevelMeter : public juce::Component
{
public:
    void setLevel (float l)
    {
        const float db = juce::Decibels::gainToDecibels (juce::jlimit (0.0f, 1.2f, l), -60.0f);
        const float target = juce::jlimit (0.0f, 1.0f, (db + 40.0f) / 43.0f);
        needle += (target - needle) * (target > needle ? 0.6f : 0.25f);   // ballistics
        peak = db > -0.5f ? 8 : std::max (0, peak - 1);
        if (std::abs (needle - shown) > 0.003f || peak != shownPeak) { shown = needle; shownPeak = peak; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::ink); g.fillRoundedRectangle (r, 4);
        auto bez = r.reduced (1.4f);
        g.setColour (juce::Colour (0xff2a2c36)); g.fillRoundedRectangle (bez, 3);
        auto face = bez.reduced (3.0f).withTrimmedRight (12);
        juce::ColourGradient gr (Colours::amber.brighter (0.25f), face.getCentreX(), face.getBottom(), Colours::amber.darker (0.35f), face.getX(), face.getY(), true);
        g.setGradientFill (gr); g.fillRoundedRectangle (face, 2);
        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.55f);
        const float rad = face.getHeight() * 1.25f, a0 = -0.75f, a1 = 0.75f;
        juce::Path arc; arc.addCentredArc (pivot.x, pivot.y, rad, rad, 0, a0, a1, true);
        g.setColour (Colours::ink.withAlpha (0.8f)); g.strokePath (arc, juce::PathStrokeType (1.0f));
        juce::Path red; red.addCentredArc (pivot.x, pivot.y, rad, rad, 0, a0 + (a1 - a0) * 40.0f / 43.0f, a1, true);
        g.setColour (juce::Colour (0xffc8382e)); g.strokePath (red, juce::PathStrokeType (3.0f));
        for (int i = 0; i <= 8; ++i)
        {
            const float a = a0 + (a1 - a0) * i / 8.0f;
            g.setColour (Colours::ink.withAlpha (0.85f));
            g.drawLine ({ pivot.getPointOnCircumference (rad, a), pivot.getPointOnCircumference (rad + (i % 2 ? 3.0f : 5.0f), a) }, 1.0f);
        }
        g.setColour (Colours::ink.withAlpha (0.8f)); g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.drawText ("VU", face.withTrimmedTop (face.getHeight() * 0.5f).toNearestInt(), juce::Justification::centred);
        {
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (face.toNearestInt());
            const float a = a0 + (a1 - a0) * shown;
            g.setColour (Colours::ink); g.drawLine ({ pivot, pivot.getPointOnCircumference (rad + 4.0f, a) }, 1.4f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (face.withHeight (face.getHeight() * 0.35f));   // glass
        Theme::led (g, { bez.getRight() - 6.5f, bez.getCentreY() }, 3.0f, juce::Colour (0xffff4a3a), shownPeak > 0);
    }
    float needle = 0, shown = 0; int peak = 0, shownPeak = 0;
};
} // namespace

// =====================================================================================
class OscHeader : public juce::Component
{
public:
    OscHeader (EchoformProcessor& p, const char* prefix, const char* waveId, const char* noiseId)
        : proc (p), px (prefix),
          preview (p.apvts, waveId, noiseId, Colours::synth, prefix, [&p] (int i) { return p.tableForIndex (i); })
    {
        addAndMakeVisible (preview);
        addAndMakeVisible (load);
        load.setTooltip (T ("Eigene Wavetable laden: WAV mit 2048-Sample-Frames (z. B. aus Serum/Vital) oder ein beliebiger Klang, der automatisch in Einzelzyklen zerlegt wird."));
        load.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Wavetable oder Klang laden"), juce::File(), kAudioWildcard);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                juce::String err;
                if (! fc.getResult().existsAsFile()) return;
                if (proc.loadWavetableFile (fc.getResult(), err))
                {
                    proc.setParamValue (px + "Type", 1.0f);
                    proc.setParamValue (px + "Table", (float) customWavetableIndex());
                }
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
            });
        };
    }
    void resized() override
    {
        auto r = getLocalBounds();
        load.setBounds (r.removeFromRight (130).reduced (0, 2));
        r.removeFromRight (6);
        preview.setBounds (r);
    }
    EchoformProcessor& proc; juce::String px;
    WavePreview preview;
    juce::TextButton load { T ("Wavetable laden …") };
    std::unique_ptr<juce::FileChooser> chooser;
};

class SynthPage : public juce::Component
{
public:
    SynthPage (EchoformProcessor& p)
        : headA (p, "oscA", "oscAWave", "oscANoise"), headB (p, "oscB", "oscBWave", "oscBNoise"),
          ampView (p.apvts, { "ampA", "ampD", "ampS", "ampR" }, Colours::synth), modView (p.apvts, { "modA", "modD", "modS", "modR" }, Colours::import),
          oscA (T ("Oszillator A"), Colours::synth, p.apvts, { "oscAType", "oscATable", "oscAWarpMode", "oscAWarp", "|", "oscAWave", "oscAOct", "oscASemi", "oscAFine", "oscANoise" }, &headA, 38),
          oscB (T ("Oszillator B"), Colours::synth, p.apvts, { "oscBType", "oscBTable", "oscBWarpMode", "oscBWarp", "|", "oscBWave", "oscBOct", "oscBSemi", "oscBFine", "oscBNoise" }, &headB, 38),
          mix (T ("Mischung, FM & Unison"), Colours::synth, p.apvts, { "oscMix", "subLevel", "fmAmount", "drift", "|", "uniVoices", "uniDetune", "uniWidth" }),
          filter (T ("Filter"), Colours::synth, p.apvts, { "fltMode", "cutoff", "reso", "fltEnv", "fltKey", "fltDrive" }),
          amp (T ("Lautstärke-Hüllkurve"), Colours::synth, p.apvts, { "ampA", "ampD", "ampS", "ampR" }, &ampView, 44),
          modEnv (T ("Modulations-Hüllkurve"), Colours::import, p.apvts, { "modA", "modD", "modS", "modR" }, &modView, 44),
          modTargets (T ("Mod-Hüllkurve steuert"), Colours::import, p.apvts, { "pitchEnv", "fmEnv", "waveEnv", "mixEnv" }),
          lfo (T ("LFO"), Colours::import, p.apvts, { "lfoWave", "lfoRate", "lfoSync", "lfoDiv", "lfoPitch", "lfoFilter", "lfoAmp", "lfoDelay" }),
          voice (T ("Stimme & Spielweise"), Colours::fx, p.apvts, { "voiceMode", "glide", "velSens", "bendRange", "wheelTarget", "wheelAmount", "synthChan", "synthLevel" }),
          hit (T ("Anschlag: Pitch-Drop & Clap-Serie"), Colours::import, p.apvts, { "dropAmt", "dropTime", "dropCurve", "burstHits", "burstTime" })
    {
        for (auto* c : std::initializer_list<juce::Component*> { &oscA, &oscB, &mix, &filter, &amp, &modEnv, &modTargets, &lfo, &voice, &hit })
            addAndMakeVisible (c);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        RowLayout::layout (r.removeFromTop (30 + 38 + 2 * 84 + 8), { { &oscA, 430 }, { &oscB, 430 }, { &mix, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowHHeader - 6), { { &filter, sectionWidth (5, 1) }, { &amp, sectionWidth (4) }, { &modEnv, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &modTargets, sectionWidth (4) }, { &lfo, sectionWidth (6, 2) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &voice, sectionWidth (6, 3) }, { &hit, sectionWidth (5) } });
    }
    OscHeader headA, headB; EnvelopeView ampView, modView;
    Section oscA, oscB, mix, filter, amp, modEnv, modTargets, lfo, voice, hit;
};

#include "Ui/LabAnim.h"
#include "Ui/DrumPage.h"
#include "Ui/BassShelf.h"

// =====================================================================================
class SamplerPage : public juce::Component
{
public:
    SamplerPage (EchoformProcessor& p)
        : drums (p), proc (p), wave (Colours::sampler),
          play (T ("Wiedergabe"), Colours::sampler, p.apvts, { "smpMode", "smpRoot", "smpTune", "smpFine", "smpKeytrack", "smpReverse", "smpLoop" }),
          env (T ("Hüllkurve"), Colours::sampler, p.apvts, { "smpA", "smpD", "smpS", "smpR", "smpVel" }),
          grain (T ("Granular (Modus Granular)"), Colours::import, p.apvts, { "grainSize", "grainDensity", "grainPos", "grainScan", "grainSpray", "grainPitch", "grainWidth" }),
          mangle (T ("Verfremdung"), Colours::sampler, p.apvts, { "smpCrush", "smpDownsample", "smpDrive", "smpFltMode", "smpCutoff", "smpReso" }),
          routing (T ("Routing"), Colours::fx, p.apvts, { "smpChan", "smpKeyLow", "smpKeyHigh", "smpPan", "smpLevel", "fxToSampler:Effekte" }),
          help (T ("So geht's"), T ("Sample per Drag & Drop (z. B. aus der Cubase-MediaBay) auf diese Seite ziehen oder 'Sample laden' klicken. Marker S/E begrenzen den Bereich, A/B die Loop, P die Grain-Position. Granular-Modus mit Scan 0 friert den Klang ein, negative Werte spielen rückwärts – unabhängig von der Tonhöhe."), Colours::sampler)
    {
        auto P = [&p] (const char* id) { return p.apvts.getParameter (id); };
        wave.markers = { { P ("smpStart"), Colours::sampler, "S" }, { P ("smpEnd"), Colours::sampler, "E" },
                         { P ("smpLoopStart"), Colours::fx, "A" }, { P ("smpLoopEnd"), Colours::fx, "B" },
                         { P ("grainPos"), Colours::import, "P" } };
        wave.emptyText = T ("Kein Sample geladen.\nAudiodatei hierher ziehen oder klicken.");
        wave.onEmptyClick = [this] { choose(); };
        loadButton.onClick = [this] { choose(); };
        for (auto* c : std::initializer_list<juce::Component*> { &wave, &loadButton, &play, &env, &grain, &mangle, &routing, &help, &asInstrument, &asDrums })
            addAndMakeVisible (c);
        addChildComponent (drums);
        for (auto* b : { &asInstrument, &asDrums }) { b->setRadioGroupId (411); b->setClickingTogglesState (true); b->setColour (juce::TextButton::buttonOnColourId, Colours::sampler); }
        asInstrument.setTooltip (T ("Ein Sample, über die ganze Klaviatur gespielt")); asDrums.setTooltip (T ("64 Pads, jedes mit eigenem Sound auf einer eigenen Taste"));
        asInstrument.onClick = [this] { proc.setParamValue ("smpKit", 0); showMode(); }; asDrums.onClick = [this] { proc.setParamValue ("smpKit", 1); showMode(); };
        asInstrument.setToggleState (true, juce::dontSendNotification);
        wave.onSeek = {}; showMode();
        refresh();
    }
    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Sample laden"), juce::File(), kAudioWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) load (fc.getResult());
        });
    }
    void load (const juce::File& f)
    {
        juce::String err;
        if (! proc.loadSamplerFile (f, err))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
        refresh();
    }
    void refresh()
    {
        auto s = proc.getSample();
        if (s == nullptr) { if (shown != nullptr || ! emptyShown) { wave.setAudio (nullptr, {}); emptyShown = true; } shown = nullptr; return; }
        emptyShown = false;
        if (s.get() == shown) return;
        shown = s.get();
        juce::String cap = s->name + "   " + juce::String (s->audio.getNumSamples() / s->sampleRate, 2) + " s   "
                         + (s->pitched ? T ("erkannter Grundton: ") + juce::MidiMessage::getMidiNoteName (s->detectedRoot, true, true, 3) : T ("kein eindeutiger Grundton"));
        wave.setAudio (&s->audio, cap);
    }
    bool isKit() const { return proc.getParamValue ("smpKit") > 0.5f; }
    void showMode()
    {
        const bool kit = isKit(); if (kit == kitShown) return; kitShown = kit; (kit ? asDrums : asInstrument).setToggleState (true, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &wave, &loadButton, &play, &env, &grain, &mangle, &routing, &help }) c->setVisible (! kit);
        drums.setVisible (kit); repaint();
    }
    void poll()
    {
        showMode(); if (kitShown) return;
        wave.grains = proc.getParamValue ("smpMode") > 0.5f; wave.spray = proc.getParamValue ("grainSpray");
        refresh();
        juce::Array<float> pos; proc.getSamplerPlayPositions (pos); wave.setPlayPositions (pos);   // repaints only when something moved
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto m = r.removeFromTop (32); r.removeFromTop (6); asInstrument.setBounds (m.removeFromLeft (200)); m.removeFromLeft (6); asDrums.setBounds (m.removeFromLeft (200)); drums.setBounds (r);
        auto top = r.removeFromTop (196);
        wave.setBounds (top);
        // the load button sits inside the display, bottom right (marker handles live along the top edge, the caption bottom left)
        loadButton.setBounds (top.getRight() - 162, top.getBottom() - 46, 150, 34);
        loadButton.toFront (false);
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &play, sectionWidth (7, 1) }, { &env, sectionWidth (5) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &grain, sectionWidth (7) }, { &mangle, sectionWidth (5, 1) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH + 30), { { &routing, sectionWidth (5, 1) }, { &help, 500 } });
    }
    DrumView drums; juce::TextButton asInstrument { T ("Instrument") }, asDrums { T ("Drum-Sampler") }; bool kitShown = false;
    EchoformProcessor& proc;
    WaveformView wave;
    juce::TextButton loadButton { T ("Sample laden …") };
    Section play, env, grain, mangle, routing;
    InfoPanel help;
    std::unique_ptr<juce::FileChooser> chooser;
    const SampleData* shown = nullptr;
    bool emptyShown = false;
};

// =====================================================================================
class ImportPage : public juce::Component
{
public:
    ImportPage (EchoformProcessor& p) : proc (p), wave (Colours::import), progressBar (progress), dish (p), transport (p, Colours::import)
    {
        wave.emptyText = T ("Klang hierher ziehen (WAV, AIFF, FLAC, MP3 …)\noder klicken, um eine Datei zu wählen.\n\nCELL analysiert Tonhöhe, Hüllkurve und Spektrum\nund sucht dann einen Synth-Patch, der ihn nachbildet.");
        wave.onEmptyClick = [this] { choose(); };
        chooseButton.onClick = [this] { choose(); };
        transport.onPlay = [this] { proc.previewReference(); }; wave.onSeek = [this] (float u) { proc.seekPreview (u); }; dish.howTo = help.body; dish.onPick = [this] (int i) { results[i]->onClick(); };
        toSampler.onClick = [this] { proc.referenceToSampler(); if (onSentToSampler) onSentToSampler(); };
        exportMidi.onClick = [this] { saveMidi(); };
        quality.addItemList ({ T ("Schnell (~5 s)"), T ("Normal (~15 s)"), T ("Gründlich (~40 s)") }, 1);
        quality.setSelectedId (2, juce::dontSendNotification);
        matchButton.setColour (juce::TextButton::buttonColourId, Colours::import.darker (0.3f));
        matchButton.onClick = [this]
        {
            if (proc.getMatcher().running()) { proc.getMatcher().cancel(); return; }
            proc.startMatching (quality.getSelectedId() - 1);
            lastVersion = -1;
        };
        playMatch.onClick = [this] { auditionSynth(); };
        analysis.setJustificationType (juce::Justification::topLeft);
        analysis.setFont (juce::FontOptions (14.0f));
        analysis.setColour (juce::Label::textColourId, juce::Colour (0xffd9f3ee));
        progressBar.setPercentageDisplay (false);
        for (int i = 0; i < 4; ++i)
        {
            auto* b = results.add (new VariantKey());
            b->setColour (juce::TextButton::buttonOnColourId, Colours::import);
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { proc.applyMatchResult (i); selected = i; updateResults (true); auditionSynth(); };
            addAndMakeVisible (b);
        }
        for (auto* c : std::initializer_list<juce::Component*> { &wave, &chooseButton, &toSampler, &analysis, &quality, &matchButton, &progressBar, &playMatch, &dish, &transport })
            addAndMakeVisible (c);
        addChildComponent (exportMidi);
        refresh();
        updateResults (true);
    }

    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Klang importieren"), juce::File(), kAudioWildcard);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) load (fc.getResult());
        });
    }
    void load (const juce::File& f)
    {
        juce::String err;
        if (! proc.importReference (f, err)) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err); return; }
        selected = -1; refresh(); updateResults (true);
        proc.startMatching (quality.getSelectedId() - 1);   // start right away
        lastVersion = -1;
    }
    void refresh()
    {
        const auto& m = proc.getReferenceMono();
        if (m.empty()) { analysis.setText (T ("Noch kein Klang importiert."), juce::dontSendNotification); return; }
        wave.setAudioMono (m, proc.getReferenceName());
        auto txt = proc.getReferenceAnalysis().describe();
        if (proc.referenceIsLoop())
        {
            int n = 0; for (auto& e : proc.getReferenceNotes()) if (e.midi >= 0) ++n;
            txt = T ("Loop/Melodie erkannt: ") + juce::String (n) + T (" Noten. Nachgebaut wird eine Note daraus, die Melodie gibt es als MIDI.\n") + txt;
        }
        analysis.setText (txt, juce::dontSendNotification);
        exportMidi.setVisible (proc.referenceIsLoop());
    }
    void saveMidi()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Melodie als MIDI speichern"),
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (proc.getReferenceName() + ".mid"), "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f != juce::File() && ! proc.exportReferenceMidi (f.withFileExtension ("mid")))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", T ("MIDI-Datei konnte nicht gespeichert werden."));
        });
    }
    void auditionSynth()
    {
        const auto& a = proc.getReferenceAnalysis();
        if (! a.valid) return;
        proc.audition (a.pitched ? a.midiNote : 60, 0.8f, (float) juce::jlimit (0.06, 8.0, (double) a.holdTime));
    }
    void updateResults (bool force)
    {
        auto& mt = proc.getMatcher();
        const bool running = mt.running();
        progress = running ? mt.progress() : (mt.results().empty() ? 0.0 : 1.0);
        progressBar.setTextToDisplay (running ? T ("Suche läuft … beste Ähnlichkeit ") + juce::String (mt.bestScore()) + " %"
                                              : (mt.results().empty() ? T ("bereit") : T ("fertig – Variante wählen und anhören")));
        matchButton.setButtonText (running ? T ("Abbrechen") : T ("Nachbauen"));
        const bool justFinished = wasRunning && ! running;
        wasRunning = running;
        if (justFinished && autoApply && selected < 0 && ! mt.results().empty())
        {
            selected = 0; proc.applyMatchResult (0); force = true;
        }
        if (! force && mt.resultsVersion() == lastVersion) return;
        lastVersion = mt.resultsVersion();
        auto res = mt.results();
        for (int i = 0; i < 4; ++i)
        {
            auto* b = results[i];
            if (i < (int) res.size())
            {
                b->setEnabled (true);
                b->setButtonText (T ("Variante ") + juce::String (i + 1) + (res[(size_t) i].table != nullptr ? T (" (Resynthese)") : juce::String())
                                  + "  ·  " + juce::String (res[(size_t) i].score) + T (" % ähnlich"));
            }
            else { b->setEnabled (false); b->setButtonText (T ("Variante ") + juce::String (i + 1)); }
            b->setScore (i < (int) res.size() ? res[(size_t) i].score : 0); dish.picked = selected;
            b->setToggleState (i == selected, juce::dontSendNotification);
        }
    }
    void poll() { updateResults (false); wave.setProgress (proc.previewProgress()); }
    void resized() override
    {
        auto r = getLocalBounds();
        auto left = r.removeFromLeft (r.getWidth() * 58 / 100);
        r.removeFromLeft (12);
        // left: the sound and what CELL hears in it; right: rebuilding it, with the how-to under the variants
        exportMidi.setBounds (left.removeFromBottom (30).removeFromLeft (260));
        left.removeFromBottom (8);
        analysisScreen = left.removeFromBottom (112);
        analysis.setBounds (analysisScreen.reduced (16, 12));
        left.removeFromBottom (12);
        auto row = left.removeFromBottom (36);
        left.removeFromBottom (8);
        wave.setBounds (left);
        chooseButton.setBounds (row.removeFromLeft (128)); row.removeFromLeft (8);
        toSampler.setBounds (row.removeFromLeft (200)); row.removeFromLeft (10); transport.setBounds (row);

        auto top = r.removeFromTop (36);
        quality.setBounds (top.removeFromLeft (180)); top.removeFromLeft (8);
        matchButton.setBounds (top);
        r.removeFromTop (8);
        progressBar.setBounds (r.removeFromTop (26));
        r.removeFromTop (12);
        for (int k = 0; k < 4; ++k) { auto line = k % 2 == 0 ? r.removeFromTop (50) : resultRow; if (k % 2 == 0) { resultRow = line; results[k]->setBounds (resultRow.removeFromLeft ((resultRow.getWidth() - 6) / 2)); resultRow.removeFromLeft (6); } else { results[k]->setBounds (line); r.removeFromTop (6); } }
        r.removeFromTop (2);
        playMatch.setBounds (r.removeFromTop (36));
        dish.setBounds (r.withTrimmedTop (8).withTrimmedBottom (4));
    }
    void paint (juce::Graphics& g) override
    {
        analysisGlass = Theme::crt (g, analysisScreen.toFloat());
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! analysisGlass.isEmpty()) Theme::crtOverlay (g, analysisGlass);
    }
    juce::Rectangle<int> analysisScreen;
    juce::Rectangle<float> analysisGlass;

    std::function<void()> onSentToSampler;
    EchoformProcessor& proc;
    WaveformView wave;
    juce::TextButton chooseButton { T ("Datei wählen …") }, toSampler { T ("In den Sampler übernehmen") };
    juce::TextButton exportMidi { T ("Melodie als MIDI speichern …") };
    juce::TextButton matchButton { T ("Nachbauen") }, playMatch { T ("Nachbau anhören") };
    juce::ComboBox quality;
    juce::Label analysis;
    double progress = 0;
    juce::ProgressBar progressBar;
    juce::OwnedArray<VariantKey> results; juce::Rectangle<int> resultRow;
    InfoPanel help { T ("Klang-Import"), T ("1. Klang importieren – die Analyse startet automatisch.\n2. CELL rendert tausende Kandidaten-Patches und vergleicht sie spektral mit dem Original (evolutionäre Suche). Bei tonalen Klängen baut es zusätzlich eine Resynthese-Wavetable aus dem Original selbst – sie trifft Synths, Bässe und 808s am genauesten.\n3. Die besten, möglichst unterschiedlichen Ergebnisse erscheinen rechts als Varianten. Klick lädt die Variante in den Synth und spielt sie an. Die Taste mit dem erkannten Ton spielt genau diesen Ton.\nLoops und Melodien: CELL schneidet eine saubere Note heraus und baut das Instrument nach; die erkannten Noten lassen sich als MIDI-Datei speichern.\n4. Danach frei weiterformen, mutieren oder als Preset speichern (die Resynthese-Wavetable wird im Preset mitgespeichert). 'Zurück' im Kopfbereich macht das Laden rückgängig."), Colours::import };
    EvolutionDish dish; PreviewTransport transport;
    std::unique_ptr<juce::FileChooser> chooser;
    int lastVersion = -1, selected = -1;
    bool autoApply = true, wasRunning = false;
};


// =====================================================================================
// Output monitor: oscilloscope (mid signal, triggered on a rising zero crossing so a held note stands still),
// stereo field (goniometer) and readouts for peak and phase correlation. Paints only while sound comes out.
class OutputMonitor : public juce::Component, private juce::Timer
{
public:
    // the timer keeps ticking (a page switch hides the parent, which children are not told about); off screen it returns at once
    // 12 frames/s and only the screens are redrawn (readouts at 3 per second): everything here also runs through the tube warp
    explicit OutputMonitor (EchoformProcessor& p) : proc (p) { startTimerHz (12); }
    void timerCallback() override
    {
        if (! isShowing()) { silent = true; lastCount = -1; return; }
        // the sample count, not the ring position: with 512-sample blocks the position can come round to the same place
        const auto count = proc.scopeCount.load (std::memory_order_acquire);
        if (count == lastCount)                             // no new audio (transport stopped, plug-in idle)
        {
            if (! silent) { silent = true; repaintScreens(); }
            return;
        }
        lastCount = count;
        const int w = proc.scopeWrite.load (std::memory_order_relaxed);
        constexpr int N = EchoformProcessor::scopeSize;
        float peak = 0.0f; double lr = 0, ll = 0, rr = 0;
        for (int i = 0; i < N; ++i)
        {
            const int k = (w + i) & (N - 1);
            L[(size_t) i] = proc.scopeL[(size_t) k].load (std::memory_order_relaxed);
            R[(size_t) i] = proc.scopeR[(size_t) k].load (std::memory_order_relaxed);
            peak = std::max ({ peak, std::abs (L[(size_t) i]), std::abs (R[(size_t) i]) });
            lr += L[(size_t) i] * R[(size_t) i]; ll += L[(size_t) i] * L[(size_t) i]; rr += R[(size_t) i] * R[(size_t) i];
        }
        const bool nowSilent = peak < 1.0e-4f;
        if (nowSilent && silent) return;
        silent = nowSilent;
        peakHold = peak > peakHold ? peak : peakHold * 0.94f;
        corr = (ll > 1e-9 && rr > 1e-9) ? (float) (lr / std::sqrt (ll * rr)) : 1.0f;
        repaintScreens();
    }
    void repaintScreens()
    {
        if (screens.size() < 3) { repaint(); return; }
        repaint (screens[0].getSmallestIntegerContainer().expanded (2));
        repaint (screens[1].getSmallestIntegerContainer().expanded (2));
        // the readouts only when what they show has changed
        const int sig = silent ? -1 : juce::roundToInt (juce::Decibels::gainToDecibels (peakHold, -90.0f) * 10.0f) * 1000 + juce::roundToInt (corr * 100.0f);
        if (sig != shownReadout && (silent || ++readoutTick % 4 == 0)) { shownReadout = sig; repaint (screens[2].getSmallestIntegerContainer().expanded (2)); }
    }
    void resized() override { screens.clear(); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Theme::metalPanel (g, *this, r, Colours::panel);
        Theme::labelPlate (g, { 16.0f, 6.0f, r.getWidth() - 40.0f, 19.0f }, T ("Ausgangs-Monitor"), Colours::fx);
        auto body = r.reduced (8).withTrimmedTop (24);
        juce::Rectangle<float> goni, read;
        bool stacked = false;
        if (body.getHeight() > body.getWidth() * 0.7f)   // tall: scope on top; stereo field and readouts side by side below
        {
            auto low = body.removeFromBottom (std::min (body.getWidth() * 0.55f, body.getHeight() * 0.55f));
            body.removeFromBottom (8);
            goni = low.removeFromLeft (low.getHeight()).reduced (2);
            low.removeFromLeft (10);
            read = low; stacked = true;
        }
        else
        {
            read = body.removeFromBottom (34);
            goni = body.removeFromRight (body.getHeight()).reduced (2);
            body.removeFromRight (8);
        }
        const juce::Colour phos (0xff8ff0d8);
        screens = { body, goni, read };

        // ---- oscilloscope
        {
            auto glass = Theme::crt (g, *this, body);
            grid (g, glass, 8, 4);
            if (! silent)
            {
                constexpr int N = EchoformProcessor::scopeSize, span = 1024;
                int start = N - span;                       // newest window by default
                for (int i = N - span - 1; i > N - 2 * span; --i)   // look back for a rising zero crossing
                {
                    const float a = L[(size_t) i - 1] + R[(size_t) i - 1], b = L[(size_t) i] + R[(size_t) i];
                    if (a < 0.0f && b >= 0.0f) { start = i; break; }
                }
                const float gain = 1.0f / std::max (0.25f, peakHold);   // auto range, gentle so quiet sounds are still visible
                juce::Path path;
                const auto c = glass.reduced (4);
                for (int x = 0; x < (int) c.getWidth(); ++x)
                {
                    const int i = start + x * span / juce::jmax (1, (int) c.getWidth());
                    const float v = juce::jlimit (-1.0f, 1.0f, 0.5f * (L[(size_t) i] + R[(size_t) i]) * gain);
                    const float y = c.getCentreY() - v * c.getHeight() * 0.46f;
                    if (x == 0) path.startNewSubPath (c.getX(), y); else path.lineTo (c.getX() + (float) x, y);
                }
                g.setColour (phos.withAlpha (0.25f)); g.strokePath (path, juce::PathStrokeType (4.0f));   // phosphor bloom
                g.setColour (phos); g.strokePath (path, juce::PathStrokeType (1.4f));
            }
            Theme::crtOverlay (g, *this, glass);
        }
        // ---- stereo field: mono content stands upright, wide content spreads sideways, out of phase lies flat
        {
            auto glass = Theme::crt (g, *this, goni);
            auto c = glass.reduced (6);
            g.setColour (phos.withAlpha (0.18f));
            g.drawLine (c.getCentreX(), c.getY(), c.getCentreX(), c.getBottom(), 1.0f);
            g.drawLine (c.getX(), c.getCentreY(), c.getRight(), c.getCentreY(), 1.0f);
            g.drawLine (c.getX(), c.getY(), c.getRight(), c.getBottom(), 0.6f);
            g.drawLine (c.getRight(), c.getY(), c.getX(), c.getBottom(), 0.6f);
            g.setFont (juce::FontOptions (9.0f)); g.setColour (phos.withAlpha (0.45f));
            g.drawText ("L", c.withSize (12, 12).toNearestInt(), juce::Justification::centred);
            g.drawText ("R", c.withLeft (c.getRight() - 12).withHeight (12).toNearestInt(), juce::Justification::centred);
            if (! silent)
            {
                const float gain = 0.7f / std::max (0.2f, peakHold);
                constexpr int N = EchoformProcessor::scopeSize;
                juce::Path trace;
                for (int i = N - 1024; i < N; ++i)
                {
                    const float m = (L[(size_t) i] + R[(size_t) i]) * 0.7071f * gain, sd = (L[(size_t) i] - R[(size_t) i]) * 0.7071f * gain;
                    const float x = c.getCentreX() - juce::jlimit (-1.0f, 1.0f, sd) * c.getWidth() * 0.5f;
                    const float y = c.getCentreY() - juce::jlimit (-1.0f, 1.0f, m) * c.getHeight() * 0.5f;
                    if (i == N - 1024) trace.startNewSubPath (x, y); else trace.lineTo (x, y);
                }
                g.setColour (phos.withAlpha (0.18f)); g.strokePath (trace, juce::PathStrokeType (3.0f));
                g.setColour (phos.withAlpha (0.8f)); g.strokePath (trace, juce::PathStrokeType (0.9f));
            }
            Theme::crtOverlay (g, *this, glass);
        }
        // ---- readouts
        {
            auto lcd = read.reduced (0, 4);
            const float db = juce::Decibels::gainToDecibels (peakHold, -90.0f);
            const auto peakText = silent ? juce::String ("Spitze  --") : T ("Spitze  ") + juce::String (db, 1) + " dB";
            const auto corrText = silent ? juce::String ("Phase  --") : T ("Phase  ") + (corr >= 0 ? "+" : "") + juce::String (corr, 2);
            juce::Rectangle<float> a, b;
            if (stacked)
            {
                lcd = lcd.withHeight (std::min (lcd.getHeight(), 150.0f)).withY (lcd.getCentreY() - std::min (lcd.getHeight(), 150.0f) * 0.5f);
                screens.set (2, lcd);
                a = lcd.removeFromTop (30); lcd.removeFromTop (10);
                b = lcd.removeFromTop (30); lcd.removeFromTop (14);
                // phase bar: -1 (out of phase, vanishes in mono) .. +1 (mono)
                auto bar = lcd.removeFromTop (16);
                Theme::lcdWindow (g, bar);
                auto in = bar.reduced (4, 4);
                g.setColour (Colours::lcdInk.withAlpha (0.35f)); g.drawVerticalLine ((int) in.getCentreX(), in.getY() - 2, in.getBottom() + 2);
                if (! silent)
                {
                    const float x = in.getCentreX() + juce::jlimit (-1.0f, 1.0f, corr) * in.getWidth() * 0.5f;
                    g.setColour (corr < 0.0f ? juce::Colour (0xffa3271c) : Colours::lcdInk);
                    g.fillRect (juce::Rectangle<float> (std::min (x, in.getCentreX()), in.getY(), std::abs (x - in.getCentreX()) + 1.0f, in.getHeight()));
                }
                g.setColour (Colours::ink.withAlpha (0.7f)); g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
                auto lab = lcd.removeFromTop (14);
                g.drawText ("-1", lab.toNearestInt(), juce::Justification::left);
                g.drawText ("0", lab.toNearestInt(), juce::Justification::centred);
                g.drawText ("+1", lab.toNearestInt(), juce::Justification::right);
            }
            else
            {
                a = lcd.removeFromLeft (lcd.getWidth() * 0.5f).reduced (4, 0); b = lcd.reduced (4, 0);
            }
            readout (g, a, peakText, db > -0.3f && ! silent ? juce::Colour (0xffa3271c) : Colours::lcdInk);
            readout (g, b, corrText, corr < 0.0f && ! silent ? juce::Colour (0xffa3271c) : Colours::lcdInk);
        }
    }
private:
    static void grid (juce::Graphics& g, juce::Rectangle<float> c, int nx, int ny)
    {
        g.setColour (juce::Colour (0xff8ff0d8).withAlpha (0.08f));
        for (int i = 1; i < nx; ++i) g.drawVerticalLine ((int) (c.getX() + c.getWidth() * i / nx), c.getY(), c.getBottom());
        for (int i = 1; i < ny; ++i) g.drawHorizontalLine ((int) (c.getY() + c.getHeight() * i / ny), c.getX(), c.getRight());
        g.setColour (juce::Colour (0xff8ff0d8).withAlpha (0.16f));
        g.drawHorizontalLine ((int) c.getCentreY(), c.getX(), c.getRight());
    }
    static void readout (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& t, juce::Colour c)
    {
        Theme::lcdWindow (g, r);
        g.setColour (c); g.setFont (Theme::mono (14.0f));
        g.drawText (t, r.toNearestInt(), juce::Justification::centred);
    }
    EchoformProcessor& proc;
    std::array<float, EchoformProcessor::scopeSize> L {}, R {};
    int64_t lastCount = -1; bool silent = true;
    float peakHold = 0.0f, corr = 1.0f;
    juce::Array<juce::Rectangle<float>> screens;
    int shownReadout = -2, readoutTick = 0;
};
#include "Ui/FxRack.h"

// =====================================================================================
class ScaleKeyboard : public juce::MidiKeyboardComponent
{
public:
    ScaleKeyboard (EchoformProcessor& p)
        : juce::MidiKeyboardComponent (p.keyboardState, horizontalKeyboard), proc (p) {}
    void checkScale()
    {
        const bool kitNow = proc.getParamValue ("smpKit") > 0.5f && proc.getParamValue ("smpOn") > 0.5f; juce::uint32 kitSig = 0;
        if (kitNow) for (int i = 0; i < DrumEngine::numPads; ++i) if (const auto& pd = proc.pad (i); pd.smp != nullptr) kitSig = kitSig * 31 + (juce::uint32) (pd.set.note + 1 + pd.category.hashCode());
        if (kitNow != kit || kitSig != lastKit) { kit = kitNow; lastKit = kitSig; repaint(); }
        const int sig = (proc.getParamValue ("scaleOn") > 0.5f ? 1000 : 0) + (int) proc.getParamValue ("scaleRoot") * 20 + (int) proc.getParamValue ("scaleType");
        if (sig != lastSig) { lastSig = sig; repaint(); }
    }
    bool playable (int note) const
    {
        if (lastSig < 1000) return true;
        return scaleContains ((int) proc.getParamValue ("scaleRoot"), (int) proc.getParamValue ("scaleType"), note);
    }
    // keys that play a pad of the drum sampler carry a light in the colour of their sound
    void padLight (int note, juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (! kit) return; const int i = proc.padForNote (note); if (i < 0) return; const auto c = LibraryPage::categoryColour (proc.pad (i).category);
        g.setColour (Colours::ink.withAlpha (0.6f)); g.fillRoundedRectangle (r.expanded (1.2f), 3); g.setColour (c.brighter (0.2f)); g.fillRoundedRectangle (r, 2.2f);
    }
    bool isRoot (int note) const { return lastSig >= 1000 && note % 12 == (int) proc.getParamValue ("scaleRoot"); }
    void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour line, juce::Colour text) override
    {
        const bool ok = playable (note);
        juce::Colour c = ok ? juce::Colour (0xffe9e0c4) : juce::Colour (0xff5d625c);
        if (ok && lastSig >= 1000) c = isRoot (note) ? Colours::synth.overlaidWith (juce::Colours::white.withAlpha (0.2f)) : juce::Colour (0xfff3ecd6);
        if (down) c = Colours::synth;
        else if (over && ok) c = c.darker (0.08f);
        g.setColour (c); g.fillRect (area);
        g.setColour (c.darker (0.18f)); g.fillRect (area.withTop (area.getBottom() - 5));
        g.setColour (Colours::ink); g.fillRect (area.withWidth (1.2f));
        juce::ignoreUnused (line); padLight (note, g, area.withTrimmedTop (area.getHeight() * 0.70f).withHeight (6).reduced (5, 0));
        if (note % 12 == 0)
        {
            g.setColour (text); g.setFont (juce::FontOptions (10.0f));
            g.drawText (getWhiteNoteText (note), area.withTrimmedLeft (2).withTrimmedBottom (2), juce::Justification::bottomLeft);
        }
    }
    void drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool down, bool over, juce::Colour) override
    {
        const bool ok = playable (note);
        juce::Colour c = ok ? juce::Colour (0xff1b1f1d) : juce::Colour (0xff7d8079);
        if (ok && lastSig >= 1000) c = isRoot (note) ? Colours::synth.darker (0.45f) : juce::Colour (0xff1f3a33);
        if (down) c = Colours::synth;
        else if (over && ok) c = c.brighter (0.2f);
        g.setColour (Colours::ink); g.fillRect (area);
        auto k = area.reduced (1.5f, 0.0f).withTrimmedBottom (1.5f);
        g.setColour (c); g.fillRect (k);
        g.setColour (c.brighter (0.25f)); g.fillRect (k.withTop (k.getBottom() - 6).reduced (2, 0));
        padLight (note, g, k.withTrimmedTop (k.getHeight() * 0.55f).withHeight (5).reduced (2.5f, 0));
    }
    EchoformProcessor& proc;
    int lastSig = -1; bool kit = false; juce::uint32 lastKit = 0;
};

// =====================================================================================
// XY pad of the Bass-Labor: drag the dot to set grit (drive, left/right) and brightness (cutoff, down/up) at once
class CharacterPad : public juce::Component, private juce::Timer
{
public:
    CharacterPad (juce::AudioProcessorValueTreeState& s)
        : px (s.getParameter ("bassDrive")), py (s.getParameter ("bassCutoff"))
    {
        ax = std::make_unique<juce::ParameterAttachment> (*px, [this] (float) { wake(); });
        ay = std::make_unique<juce::ParameterAttachment> (*py, [this] (float) { wake(); });
    }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        Theme::metalPanel (g, *this, b, Colours::panel);
        Theme::labelPlate (g, { 14.0f, 6.0f, b.getWidth() - 28.0f, 19.0f }, T ("Charakter-Pad"), Colours::sampler);
        auto glass = Theme::crt (g, b.reduced (8).withTrimmedTop (22));
        pad = glass.reduced (10, 8);
        g.setColour (Colours::phosphor.withAlpha (0.10f));
        for (int i = 1; i < 4; ++i) { g.fillRect (pad.getX() + pad.getWidth() * i / 4.0f, pad.getY(), 1.0f, pad.getHeight()); g.fillRect (pad.getX(), pad.getY() + pad.getHeight() * i / 4.0f, pad.getWidth(), 1.0f); }
        g.setFont (Theme::mono (11.0f)); g.setColour (Colours::phosphor.withAlpha (0.5f));
        g.drawText (T ("SAUBER"), pad.toNearestInt().removeFromBottom (14), juce::Justification::bottomLeft);
        g.drawText (T ("DRECKIG"), pad.toNearestInt().removeFromBottom (14), juce::Justification::bottomRight);
        g.drawText (T ("HELL"), pad.toNearestInt().removeFromTop (14), juce::Justification::topLeft);
        // trail (fading history) + the dot
        const auto p = dotPos();
        for (size_t i = 0; i < trail.size(); ++i)
        {
            const float a = (float) (i + 1) / (float) trail.size();
            g.setColour (Colours::sampler.withAlpha (0.25f * a)); g.fillEllipse (juce::Rectangle<float> (6 + 6 * a, 6 + 6 * a).withCentre (trail[i]));
        }
        const float pulse = 0.5f + 0.5f * std::sin (phase);
        g.setColour (Colours::sampler.withAlpha (0.18f + 0.12f * pulse)); g.fillEllipse (juce::Rectangle<float> (34, 34).withCentre (p));
        g.setColour (Colours::sampler.brighter (0.3f)); g.fillEllipse (juce::Rectangle<float> (14, 14).withCentre (p));
        g.setColour (juce::Colour (0xffe9f3ef)); g.drawEllipse (juce::Rectangle<float> (18, 18).withCentre (p), 1.4f);
        g.setColour (Colours::sampler.withAlpha (0.35f));
        g.drawLine (pad.getX(), p.y, pad.getRight(), p.y, 0.8f); g.drawLine (p.x, pad.getY(), p.x, pad.getBottom(), 0.8f);
    }
    void mouseDown (const juce::MouseEvent& e) override { ax->beginGesture(); ay->beginGesture(); mouseDrag (e); wake(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (pad.isEmpty()) return;
        const float x = juce::jlimit (0.0f, 1.0f, (e.position.x - pad.getX()) / pad.getWidth());
        const float y = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - pad.getY()) / pad.getHeight());
        ax->setValueAsPartOfGesture (x);
        ay->setValueAsPartOfGesture (60.0f * std::pow (200.0f, y));    // 60 Hz .. 12 kHz
    }
    void mouseUp (const juce::MouseEvent&) override { ax->endGesture(); ay->endGesture(); }
private:
    juce::Point<float> dotPos() const
    {
        const float x = px->getValue();
        const float cut = py->convertFrom0to1 (py->getValue());
        const float y = juce::jlimit (0.0f, 1.0f, std::log (std::max (60.0f, cut) / 60.0f) / std::log (200.0f));
        return { pad.getX() + x * pad.getWidth(), pad.getBottom() - y * pad.getHeight() };
    }
    // the pad only animates while it is being moved (and briefly after), so it costs nothing when idle
    void wake()
    {
        activeUntil = juce::Time::getMillisecondCounter() + 1200;
        if (! isTimerRunning()) startTimerHz (30);
        repaint();
    }
    void timerCallback() override
    {
        const bool active = juce::Time::getMillisecondCounter() < activeUntil || isMouseButtonDown();
        if (active) phase += 0.12f;
        else phase *= 0.8f;            // settle the pulse
        const auto p = dotPos();
        if (active && (trail.empty() || trail.back().getDistanceFrom (p) > 0.5f)) trail.push_back (p);
        else if (! trail.empty()) trail.erase (trail.begin());
        if (trail.size() > 14) trail.erase (trail.begin());
        if (! active && trail.empty() && std::abs (phase) < 0.01f) { phase = 0; stopTimer(); }
        repaint();
    }
    juce::uint32 activeUntil = 0;
    juce::RangedAudioParameter* px; juce::RangedAudioParameter* py;
    std::unique_ptr<juce::ParameterAttachment> ax, ay;
    juce::Rectangle<float> pad;
    std::vector<juce::Point<float>> trail;
    float phase = 0;
};

class BassPage : public juce::Component
{
public:
    BassPage (EchoformProcessor& p)
        : proc (p),
          bassSec (T ("Bass"), Colours::sampler, p.apvts, { "bassMode", "bassOct", "bassShape", "bassMono", "bassGlide", "bassGlideMode", "bassBend" }),
          drop (T ("808-Pitch-Drop"), Colours::sampler, p.apvts, { "bassDrop", "bassDropTime" }),
          env (T ("Hüllkurve"), Colours::sampler, p.apvts, { "bassA", "bassDecay", "bassS", "bassR" }),
          reese (T ("Reese"), Colours::import, p.apvts, { "reeseDetune", "reeseWidth", "reeseMove" }),
          tone (T ("Filter & Verzerrung"), Colours::sampler, p.apvts, { "bassCutoff", "bassReso", "bassFltEnv", "bassDistType", "bassDrive" }),
          routing (T ("Routing"), Colours::fx, p.apvts, { "bassChan", "bassKeyLow", "bassKeyHigh", "bassLevel" }),
          subSec (T ("Sub-Schicht"), Colours::sampler, p.apvts, { "bsubOn", "bsubOct", "bsubShape", "bsubLevel" }),
          bus (T ("Druck & Mono"), Colours::fx, p.apvts, { "bassComp", "bassMonoLo" }),
          wobble (T ("Wobble"), Colours::import, p.apvts, { "bLfoAmt", "bLfoSync", "bLfoDiv", "bLfoRate", "bLfoShape" }),
          smpLayer (T ("Sample-Schicht"), Colours::sampler, p.apvts, { "bsmpOn", "bsmpLevel", "bsmpTune", "bsmpRoot", "bsmpStart" }, &smpHeader, 28),
          xyPad (p.apvts),
          kick (T ("Kick-Layer"), Colours::synth, p.apvts, { "kickOn", "kickSource", "kickTone", "kickPunch", "kickDecay", "kickClick", "kickTune", "kickLevel" }, &kickHeader, 32),
          glue (T ("Kick ↔ Bass"), Colours::synth, p.apvts, { "bassOffset", "kickDuck" }),
          shelf (p), info (T ("So geht's"), T ("Sub: reine Tiefbass-Welle. 808: Sub mit Pitch-Drop und langem Ausklang. Reese: vier verstimmte Sägezähne plus Sub. Die Kick startet mit jeder neuen Note; „Ducking“ lässt den Bass der Kick ausweichen, „Versatz“ setzt den Bass später ein. Glide-Noten: Im Mono-Modus gleiten überlappende Noten wie bei einer 808 (Glide-Modus „Immer“ gleitet auch bei getrennten Noten); Pitchbend biegt den Bass um bis zu ±24 Halbtöne."), Colours::sampler)
    {
        addAndMakeVisible (shelf);
        kickHeader.addAndMakeVisible (loadKick);
        kickHeader.addAndMakeVisible (kickName);
        kickName.setColour (juce::Label::textColourId, Colours::dim);
        kickName.setFont (juce::FontOptions (12.0f));
        loadKick.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Kick-Sample laden"), juce::File(), kAudioWildcard);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                juce::String err;
                if (fc.getResult().existsAsFile() && ! proc.loadKickFile (fc.getResult(), err))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
            });
        };
        smpHeader.addAndMakeVisible (loadSmp);
        smpHeader.addAndMakeVisible (smpName);
        smpName.setColour (juce::Label::textColourId, Colours::dim);
        smpName.setFont (juce::FontOptions (12.0f));
        loadSmp.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (T ("Bass-Sample laden (808, Bass-One-Shot)"), juce::File(), kAudioWildcard);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
            {
                juce::String err;
                if (fc.getResult().existsAsFile() && ! proc.loadBassSampleFile (fc.getResult(), err))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
            });
        };
        for (auto* c : std::initializer_list<juce::Component*> { &bassSec, &drop, &env, &reese, &tone, &routing, &kick, &glue, &subSec, &bus, &wobble, &smpLayer, &xyPad })
            addAndMakeVisible (c);
        juce::ignoreUnused (info);
    }
    void poll()
    {
        auto k = proc.getKickSample();
        kickName.setText (k != nullptr ? T ("Sample: ") + k->name : T ("kein Kick-Sample (Synth-Kick aktiv)"), juce::dontSendNotification);
        auto b = proc.getBassSample();
        smpName.setText (b != nullptr ? b->name : T ("kein Sample"), juce::dontSendNotification);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        shelf.setBounds (r.removeFromTop (94));
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &bassSec, sectionWidth (6, 2) }, { &drop, sectionWidth (2) }, { &env, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &reese, sectionWidth (3) }, { &tone, sectionWidth (4, 1) }, { &subSec, sectionWidth (4) }, { &bus, sectionWidth (2) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH + 28), { { &wobble, sectionWidth (3, 2) }, { &smpLayer, sectionWidth (5) }, { &xyPad, 300 } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH + 32), { { &kick, sectionWidth (7, 1) }, { &glue, sectionWidth (2) }, { &routing, sectionWidth (3, 1) } });
        loadKick.setBounds (0, 0, 170, kickHeader.getHeight());
        kickName.setBounds (180, 0, kickHeader.getWidth() - 180, kickHeader.getHeight());
        loadSmp.setBounds (0, 0, 150, smpHeader.getHeight());
        smpName.setBounds (156, 0, smpHeader.getWidth() - 156, smpHeader.getHeight());
    }
    EchoformProcessor& proc;
    juce::Component kickHeader;
    juce::TextButton loadKick { T ("Kick-Sample laden …") };
    juce::Label kickName;
    juce::Component smpHeader;
    juce::TextButton loadSmp { T ("Sample laden …") };
    juce::Label smpName;
    Section bassSec, drop, env, reese, tone, routing, kick, glue, subSec, bus, wobble, smpLayer;
    CharacterPad xyPad;
    InfoPanel info;
    BassShelf shelf;
    std::unique_ptr<juce::FileChooser> chooser;
};

// =====================================================================================
// ---- sample browser: category pads, a sound map you can play by hovering, a big readable result list
namespace sbrowse
{
inline juce::Colour categoryColour (const juce::String& c)
{
    static const juce::Colour cols[] = { juce::Colour (0xffd2668c), juce::Colour (0xffd88a48), juce::Colour (0xffd4b04e), juce::Colour (0xffa3b35c),
                                         juce::Colour (0xff6fae7a), juce::Colour (0xff52aeb0), juce::Colour (0xff6290c2), juce::Colour (0xff8b88c4),
                                         juce::Colour (0xffb57fb8), juce::Colour (0xffc46b5c), juce::Colour (0xff958f80) };
    const int i = SampleLibrary::categories().indexOf (c);
    return i >= 0 ? cols[i] : cols[10];
}

inline float hash01 (const juce::String& s, int salt)
{
    return (float) ((juce::uint32) (s.hashCode() * 2654435761u + (juce::uint32) salt * 40503u) % 10007u) / 10007.0f;
}
}

class SampleFinderPage;

// grid of big category keys
class CategoryPads : public juce::Component
{
public:
    explicit CategoryPads (SampleFinderPage& p) : page (p) {}
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override { const int h = padAt (e.position); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
private:
    juce::Rectangle<float> padBounds (int i) const
    {
        const float w = (getWidth() - 6.0f) / 2.0f, h = (getHeight() - 5 * 6.0f) / 6.0f;
        return { (i % 2) * (w + 6.0f), (i / 2) * (h + 6.0f), w, h };
    }
    int padAt (juce::Point<float> p) const { for (int i = 0; i < 12; ++i) if (padBounds (i).contains (p)) return i; return -1; }
    SampleFinderPage& page;
    int hover = -1;
};

// every sound as a dot: left/right = dark/bright, bottom/top = short/long. Hover to listen.
class SoundMap : public juce::Component, private juce::Timer
{
public:
    explicit SoundMap (SampleFinderPage& p) : page (p) {}
    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent&) override { if (hover >= 0) { hover = -1; repaint(); } }
    void rebuild();
    void resized() override { rebuild(); }
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    struct Dot { juce::Point<float> p; int row; juce::Colour c; juce::Point<float> now; float seed = 0; };
    void finishAnimations() { for (auto& d : dots) d.now = d.p; settle = 0; repaint(); }
    std::vector<Dot> dots;
    int hover = -1;
private:
    int dotAt (juce::Point<float> p) const;
    juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (8).withTrimmedTop (22).reduced (30, 28).withTrimmedBottom (14); }
    void timerCallback() override;
    SampleFinderPage& page;
    juce::uint32 lastPlay = 0; float clock = 0, settle = 1, level = 0; std::map<int, juce::Point<float>> before; std::vector<int> ids; std::vector<std::pair<juce::Point<float>, float>> rings; int beat = 0;
};

class SampleFinderPage : public juce::Component, public juce::ListBoxModel, private juce::Timer
{
public:
    SampleFinderPage (EchoformProcessor& p, std::function<void (int)> showPageFn)
        : proc (p), showPage (std::move (showPageFn)), pads (*this), map (*this), wave (Colours::fx), transport (p, Colours::import)
    {
        search.setTextToShowWhenEmpty (T ("Sounds suchen: Name, Ordner, Tonart, BPM …"), Colours::phosphor.withAlpha (0.45f));
        search.setColour (juce::TextEditor::backgroundColourId, Colours::slot);
        search.setColour (juce::TextEditor::outlineColourId, Colours::ink);
        search.setColour (juce::TextEditor::focusedOutlineColourId, Colours::import);
        search.setColour (juce::TextEditor::textColourId, Colours::phosphor);
        search.setColour (juce::CaretComponent::caretColourId, Colours::phosphor);
        search.onTextChange = [this] { refilter(); };
        search.onReturnKey = [this] { list.grabKeyboardFocus(); if (shown.size() > 0 && list.getSelectedRow() < 0) list.selectRow (0); };
        search.setJustification (juce::Justification::centredLeft);
        search.setIndents (12, 0);
        search.setFont (Theme::browser (18.0f));

        const char* types[] = { "Alle", "One-Shots", "Loops" };
        for (int i = 0; i < 3; ++i)
        {
            auto* b = typeButtons.add (new juce::TextButton (T (types[i])));
            b->setRadioGroupId (91); b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, Colours::fx);
            b->onClick = [this] { refilter(); };
            addAndMakeVisible (b);
        }
        typeButtons[1]->setToggleState (true, juce::dontSendNotification);
        favOnly.setClickingTogglesState (true);
        favOnly.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe2b84e));
        favOnly.onClick = [this] { refilter(); };
        autoPlay.setClickingTogglesState (true);
        autoPlay.setToggleState (true, juce::dontSendNotification);
        autoPlay.setColour (juce::TextButton::buttonOnColourId, Colours::import);
        autoPlay.setTooltip (T ("Beim Auswählen und beim Überfahren der Sound-Karte sofort vorhören"));
        randomButton.setTooltip (T ("Springt zu einem zufälligen Sound aus der aktuellen Auswahl"));
        randomButton.onClick = [this] { if (! shown.empty()) { const int r = juce::Random::getSystemRandom().nextInt ((int) shown.size()); list.selectRow (r); list.scrollToEnsureRowIsOnscreen (r); } };
        sortBox.addItemList ({ T ("Name"), T ("Kategorie"), T ("Länge"), T ("BPM"), T ("Tonart"), T ("Neueste zuerst") }, 1);
        sortBox.setSelectedId (1, juce::dontSendNotification);
        sortBox.onChange = [this] { refilter(); };
        folderButton.onClick = [this] { folderMenu(); };
        rescanButton.onClick = [this] { lib->rescan(); };
        status.setColour (juce::Label::textColourId, Colours::cream.withAlpha (0.75f));
        status.setFont (Theme::browser (13.0f));
        status.setJustificationType (juce::Justification::centredRight);

        list.setModel (this);
        list.setRowHeight (40);
        list.setMultipleSelectionEnabled (true);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);

        transport.onPlay = [this] { if (auto* e = selectedEntry()) { proc.previewFile (juce::File (e->path)); playing = e->path; } }; wave.onSeek = [this] (float u) { proc.seekPreview (u); };
        toPad.setTooltip (T ("Legt die gewählten Sounds auf freie Pads im Drum-Sampler. Du kannst sie auch auf den Tab „Sampler“ und dort auf ein Pad ziehen.")); toPad.onClick = [this] { if (onToPads && list.getNumSelectedRows() > 0) onToPads (selectedFiles()); };
        toSampler.onClick = [this] { useSelected (0); };
        toKick.onClick = [this] { useSelected (1); };
        toImport.onClick = [this] { useSelected (2); };
        reveal.onClick = [this] { if (auto* e = selectedEntry()) juce::File (e->path).revealToUser(); };
        wave.emptyText = T ("Sound wählen – Pfeiltasten blättern, Doppelklick lädt in den Sampler");

        for (auto* c : std::initializer_list<juce::Component*> { &search, &favOnly, &autoPlay, &randomButton, &sortBox, &folderButton, &rescanButton, &status,
                                                                   &pads, &map, &list, &wave, &transport, &toPad, &toSampler, &toKick, &toImport, &reveal })
            addAndMakeVisible (c);
        startTimerHz (4);
        timerCallback();
    }

    // ---------------- data
    void timerCallback() override
    {
        if (lib->version() != libVersion) { libVersion = lib->version(); all = lib->snapshot(); refilter(); }
        status.setText (lib->getFolders().isEmpty() ? T ("Noch keine Ordner – „Ordner …“ wählen.") : lib->statusText(), juce::dontSendNotification);
    }

    int typeFilter() const { for (int i = 0; i < 3; ++i) if (typeButtons[i]->getToggleState()) return i; return 0; }

    void refilter()
    {
        const auto q = search.getText().trim().toLowerCase();
        juce::StringArray words; words.addTokens (q, " ", "\"");
        words.removeEmptyStrings();
        const int type = typeFilter();
        juce::String selPath; if (auto* e = selectedEntry()) selPath = e->path;
        shown.clear();
        catCounts.clear();
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& e = all[(size_t) i];
            if (type == 1 && e.loop) continue;
            if (type == 2 && ! e.loop) continue;
            if (favOnly.getToggleState() && ! e.favourite) continue;
            bool ok = true;
            if (! words.isEmpty())
            {
                const auto hay = (e.name + " " + e.folder + " " + e.category + " " + e.keyName() + " " + (e.bpm > 0 ? juce::String ((int) e.bpm) + "bpm" : juce::String())).toLowerCase();
                for (auto& w : words) if (! hay.contains (w)) { ok = false; break; }
            }
            if (! ok) continue;
            catCounts[e.category.isEmpty() ? juce::String ("?") : e.category]++;
            if (category.isNotEmpty() && e.category != category) continue;
            shown.push_back (i);
        }
        sortShown();
        list.updateContent();
        list.deselectAllRows();
        for (int r = 0; r < (int) shown.size(); ++r) if (all[(size_t) shown[(size_t) r]].path == selPath) { list.selectRow (r, true, true); break; }
        list.repaint();
        pads.repaint();
        map.rebuild();
    }

    void sortShown()
    {
        const int col = sortBox.getSelectedId();
        std::stable_sort (shown.begin(), shown.end(), [&] (int ia, int ib)
        {
            const auto& a = all[(size_t) ia]; const auto& b = all[(size_t) ib];
            int c = 0;
            switch (col)
            {
                case 2: c = a.category.compareNatural (b.category); break;
                case 3: c = a.duration < b.duration ? -1 : (a.duration > b.duration ? 1 : 0); break;
                case 4: c = a.bpm < b.bpm ? -1 : (a.bpm > b.bpm ? 1 : 0); break;
                case 5: c = a.key - b.key; break;
                case 6: c = a.modTime > b.modTime ? -1 : (a.modTime < b.modTime ? 1 : 0); break;
                default: break;
            }
            if (c == 0) c = a.name.compareNatural (b.name);
            return c < 0;
        });
    }

    const LibEntry* entryForRow (int r) const { return juce::isPositiveAndBelow (r, (int) shown.size()) ? &all[(size_t) shown[(size_t) r]] : nullptr; }
    const LibEntry* selectedEntry() const { return entryForRow (list.getSelectedRow()); }

    void useSelected (int how)
    {
        auto* e = selectedEntry(); if (e == nullptr) return;
        juce::File f (e->path); juce::String err; bool ok = true;
        if (how == 0) { ok = proc.loadSamplerFile (f, err); if (ok) showPage (3); }
        else if (how == 1) { ok = proc.loadKickFile (f, err); if (ok) showPage (2); }
        else if (onImport) onImport (f);
        if (! ok) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
    }

    void audition (int row)
    {
        if (auto* e = entryForRow (row)) { proc.previewFile (juce::File (e->path)); playing = e->path; }
    }

    void poll() { wave.setProgress (proc.isFilePreview() ? proc.previewProgress() : -1.0f); }
    void folderMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, T ("Ordner hinzufügen …"));
        m.addItem (2, T ("Ganzen Computer durchsuchen"));
        auto folders = lib->getFolders();
        if (! folders.isEmpty())
        {
            m.addSeparator();
            m.addSectionHeader (T ("Ordner entfernen"));
            for (int i = 0; i < folders.size(); ++i) m.addItem (100 + i, folders[i]);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&folderButton), [this, folders] (int r)
        {
            if (r == 1)
            {
                chooser = std::make_unique<juce::FileChooser> (T ("Sample-Ordner wählen"), juce::File::getSpecialLocation (juce::File::userMusicDirectory));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
                {
                    if (fc.getResult().isDirectory()) lib->addFolder (fc.getResult());
                });
            }
            else if (r == 2) lib->addWholeComputer();
            else if (r >= 100) lib->removeFolder (folders[r - 100]);
        });
    }

    // ---------------- ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        auto* e = entryForRow (row);
        if (e == nullptr) return;
        const auto cc = sbrowse::categoryColour (e->category);
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (4, 2);
        if (selected)
        {
            g.setColour (cc.withAlpha (0.22f)); g.fillRoundedRectangle (r, 4);
            g.setColour (cc.darker (0.2f)); g.fillRoundedRectangle (r.withWidth (5), 2);
        }
        else if (row == map.hover) { g.setColour (cc.withAlpha (0.12f)); g.fillRoundedRectangle (r, 4); }
        g.setColour (Colours::ink.withAlpha (0.08f)); g.fillRect (r.getX() + 8, r.getBottom() + 1.5f, r.getWidth() - 16, 1.0f);
        // category tag
        auto tag = juce::Rectangle<float> (r.getX() + 12, r.getCentreY() - 9, 18, 18);
        g.setColour (Colours::ink.withAlpha (0.7f)); g.fillEllipse (tag.expanded (1));
        g.setColour (cc); g.fillEllipse (tag);
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.fillEllipse (tag.getX() + 4, tag.getY() + 3, 6, 5);
        if (e->loop)
        {
            g.setColour (Colours::ink); g.setFont (Theme::browser (10.0f, true));
            g.drawText ("L", tag.toNearestInt(), juce::Justification::centred);
        }
        // name + details
        const float tx = tag.getRight() + 10, star = 30;
        g.setColour (Colours::text); g.setFont (Theme::browser (16.5f, true));
        g.drawText (e->name, juce::Rectangle<float> (tx, r.getY() + 2, r.getRight() - tx - star - 4, 20), juce::Justification::centredLeft, true);
        juce::StringArray info;
        info.add (e->category);
        info.add (e->loop ? "Loop" : "One-Shot");
        if (e->key >= 0) info.add (e->keyName());
        if (e->bpm > 0) info.add (juce::String (e->bpm, e->bpm == std::floor (e->bpm) ? 0 : 1) + " BPM");
        if (e->duration > 0) info.add (juce::String (e->duration, 2) + " s");
        info.add (e->folder);
        g.setColour (Colours::dim); g.setFont (Theme::browser (13.0f));
        g.drawText (info.joinIntoString (juce::String::fromUTF8 ("  \xc2\xb7  ")), juce::Rectangle<float> (tx, r.getY() + 20, r.getRight() - tx - star - 4, 16), juce::Justification::centredLeft, true);
        g.setColour (e->favourite ? juce::Colour (0xffd8a83a) : Colours::dim.withAlpha (0.45f));
        g.setFont (Theme::browser (20.0f));
        g.drawText (juce::String::fromUTF8 (e->favourite ? "\xe2\x98\x85" : "\xe2\x98\x86"), juce::Rectangle<float> (r.getRight() - star, r.getY(), star, r.getHeight()), juce::Justification::centred);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.x > list.getWidth() - 44 && juce::isPositiveAndBelow (row, (int) shown.size()))
        {
            auto& en = all[(size_t) shown[(size_t) row]];
            en.favourite = ! en.favourite;
            lib->setFavourite (en.path, en.favourite);
            list.repaintRow (row);
        }
    }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { useSelected (0); }
    void returnKeyPressed (int) override { useSelected (0); }
    void selectedRowsChanged (int) override
    {
        auto* e = selectedEntry();
        map.repaint();
        if (e == nullptr) { wave.setAudio (nullptr, {}); return; }
        std::unique_ptr<juce::AudioFormatReader> r (proc.formatManager.createReaderFor (juce::File (e->path)));
        if (r != nullptr)
        {
            const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30));
            previewAudio.setSize ((int) juce::jlimit (1u, 2u, r->numChannels), len);
            r->read (&previewAudio, 0, len, 0, true, previewAudio.getNumChannels() > 1);
            wave.setAudio (&previewAudio, e->name);
        }
        repaint (previewArea);
        if (autoPlay.getToggleState()) { proc.previewFile (juce::File (e->path)); playing = e->path; }
    }
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override { return "echoform-samples"; }
    juce::StringArray selectedFiles() const
    {
        juce::StringArray f;
        for (int i = 0; i < list.getNumSelectedRows(); ++i)
            if (auto* e = entryForRow (list.getSelectedRow (i))) f.add (e->path);
        return f;
    }

    void paint (juce::Graphics& g) override
    {
        Theme::metalPanel (g, *this, topArea.toFloat(), Colours::panel, false);
        Theme::metalPanel (g, *this, padArea.toFloat(), Colours::panel);
        Theme::labelPlate (g, { padArea.getX() + 14.0f, padArea.getY() + 6.0f, padArea.getWidth() - 28.0f, 19.0f }, T ("Kategorien"), Colours::fx);
        Theme::metalPanel (g, *this, listArea.toFloat(), Colours::panel);
        Theme::labelPlate (g, { listArea.getX() + 14.0f, listArea.getY() + 6.0f, listArea.getWidth() - 200.0f, 19.0f },
                           juce::String ((int) shown.size()) + (shown.size() == 1 ? T (" Sound") : T (" Sounds")), Colours::fx);
        Theme::metalPanel (g, *this, previewArea.toFloat(), Colours::panel);
        // selected sound, large
        auto info = previewArea.reduced (16, 12).removeFromLeft (290).toFloat();
        auto glass = Theme::crt (g, info);
        if (auto* e = selectedEntry())
        {
            const auto cc = sbrowse::categoryColour (e->category);
            auto t = glass.reduced (12, 8);
            g.setColour (cc); g.setFont (Theme::browser (13.0f, true));
            g.drawText (Theme::upper (e->category) + (e->loop ? "  /  LOOP" : "  /  ONE-SHOT"), t.removeFromTop (18), juce::Justification::centredLeft);
            g.setColour (juce::Colour (0xffe9f3ef)); g.setFont (Theme::browser (21.0f, true));
            g.drawFittedText (e->name, t.removeFromTop (48).toNearestInt(), juce::Justification::topLeft, 2, 0.85f);
            g.setColour (Colours::phosphor); g.setFont (Theme::mono (14.0f));
            juce::String det = (e->key >= 0 ? T ("Tonart ") + e->keyName() + "   " : juce::String()) + (e->bpm > 0 ? juce::String (e->bpm, 0) + " BPM   " : juce::String())
                             + (e->duration > 0 ? juce::String (e->duration, 2) + " s" : juce::String());
            g.drawText (det, t.removeFromTop (18), juce::Justification::centredLeft);
        }
        else
        {
            g.setColour (Colours::phosphor.withAlpha (0.7f)); g.setFont (Theme::browser (15.0f));
            g.drawFittedText (T ("Kein Sound gewählt.\nKategorie antippen, über die Sound-Karte fahren oder suchen."), glass.reduced (12).toNearestInt(), juce::Justification::centredLeft, 3);
        }
        Theme::crtOverlay (g, glass);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        topArea = r.removeFromTop (52);
        {
            auto t = topArea.reduced (12, 9);
            search.setBounds (t.removeFromLeft (330)); t.removeFromLeft (10);
            for (auto* b : typeButtons) { b->setBounds (t.removeFromLeft (b == typeButtons[0] ? 64 : 92)); t.removeFromLeft (4); }
            t.removeFromLeft (6);
            favOnly.setBounds (t.removeFromLeft (112)); t.removeFromLeft (6);
            randomButton.setBounds (t.removeFromLeft (80)); t.removeFromLeft (6);
            sortBox.setBounds (t.removeFromLeft (140).reduced (0, 2)); t.removeFromLeft (6);
            folderButton.setBounds (t.removeFromLeft (96)); t.removeFromLeft (6);
            rescanButton.setBounds (t.removeFromLeft (104));
        }
        r.removeFromTop (8);
        previewArea = r.removeFromBottom (148);
        r.removeFromBottom (8);
        padArea = r.removeFromLeft (238);
        pads.setBounds (padArea.reduced (12).withTrimmedTop (22));
        r.removeFromLeft (8);
        auto mapArea = r.removeFromLeft (r.getWidth() * 44 / 100);
        map.setBounds (mapArea);
        r.removeFromLeft (8);
        listArea = r;
        status.setBounds (listArea.getRight() - 190, listArea.getY() + 5, 176, 20);
        list.setBounds (listArea.reduced (8, 8).withTrimmedTop (22));

        auto p = previewArea.reduced (16, 12);
        p.removeFromLeft (290 + 10);
        auto buttons = p.removeFromRight (380);
        wave.setBounds (p.withTrimmedRight (10));
        auto row1 = buttons.removeFromTop (38);
        transport.setBounds (row1.removeFromLeft (250)); row1.removeFromLeft (6);
        autoPlay.setBounds (row1);
        buttons.removeFromTop (6);
        auto row2 = buttons.removeFromTop (38);
        toSampler.setBounds (row2.removeFromLeft (128)); row2.removeFromLeft (6); toPad.setBounds (row2.removeFromLeft (112)); row2.removeFromLeft (6);
        toKick.setBounds (row2);
        buttons.removeFromTop (6);
        auto row3 = buttons.removeFromTop (38);
        toImport.setBounds (row3.removeFromLeft (185)); row3.removeFromLeft (8);
        reveal.setBounds (row3);
    }

    EchoformProcessor& proc;
    std::function<void (int)> showPage;
    std::function<void (const juce::File&)> onImport; std::function<void (const juce::StringArray&)> onToPads; PreviewTransport transport; juce::String playing;
    juce::SharedResourcePointer<SampleLibrary> lib;
    std::vector<LibEntry> all;
    std::vector<int> shown;
    std::map<juce::String, int> catCounts;
    juce::String category;
    int libVersion = -1;
    juce::TextEditor search;
    juce::OwnedArray<juce::TextButton> typeButtons;
    juce::TextButton favOnly { juce::String::fromUTF8 ("\xe2\x98\x85 ") + T ("Favoriten") }, autoPlay { T ("Auto-Vorhören") }, randomButton { T ("Zufall") };
    juce::ComboBox sortBox;
    juce::TextButton folderButton { T ("Ordner …") }, rescanButton { T ("Neu scannen") };
    juce::Label status;
    CategoryPads pads;
    SoundMap map;
    juce::ListBox list;
    WaveformView wave;
    juce::AudioBuffer<float> previewAudio;
    juce::TextButton toSampler { T ("In den Sampler") },
                     toKick { T ("Als Bass-Kick") }, toPad { T ("Auf ein Pad") }, toImport { T ("Nachbauen (Klang-Import)") }, reveal { T ("Im Ordner zeigen") };
    juce::Rectangle<int> topArea, padArea, listArea, previewArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

// ---- category pads
void CategoryPads::paint (juce::Graphics& g)
{
    const auto& cats = SampleLibrary::categories();
    for (int i = 0; i < 12; ++i)
    {
        const juce::String name = i == 0 ? T ("Alle") : cats[i - 1];
        const bool sel = i == 0 ? page.category.isEmpty() : page.category == name;
        int count = 0;
        if (i == 0) for (auto& [k, v] : page.catCounts) count += v;
        else if (auto it = page.catCounts.find (name); it != page.catCounts.end()) count = it->second;
        const auto cc = i == 0 ? Colours::cream.darker (0.25f) : sbrowse::categoryColour (name);
        auto r = padBounds (i);
        const float press = sel ? 2.0f : 0.0f;
        g.setColour (Colours::ink); g.fillRoundedRectangle (r, 5);
        auto cap = r.reduced (1.5f).withTrimmedBottom (3.0f - press).translated (0, press);
        const auto base = sel ? cc : juce::Colour (0xffd3c9b1).interpolatedWith (cc, hover == i ? 0.25f : 0.12f);
        g.setColour (base.darker (0.3f)); g.fillRoundedRectangle (cap, 4);
        auto face = cap.reduced (2.5f, 1.5f).withTrimmedBottom (3);
        juce::ColourGradient fg (base.brighter (0.12f), face.getX(), face.getY(), base.darker (0.06f), face.getX(), face.getBottom(), false);
        g.setGradientFill (fg); g.fillRoundedRectangle (face, 3);
        Theme::grime (g, face, 0.4f, i * 7);
        g.setColour (sel ? Colours::ink.withAlpha (0.6f) : cc); g.fillRoundedRectangle (face.withWidth (5).reduced (0, 4).translated (5, 0), 2);
        g.setColour (count > 0 || i == 0 ? Colours::text : Colours::dim);
        g.setFont (Theme::browser (15.0f, true));
        g.drawFittedText (name, face.withTrimmedLeft (16).withTrimmedRight (30).toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
        g.setColour (Colours::text.withAlpha (0.6f)); g.setFont (Theme::mono (13.0f));
        g.drawText (juce::String (count), face.withTrimmedRight (6).toNearestInt(), juce::Justification::centredRight);
    }
}

void CategoryPads::mouseDown (const juce::MouseEvent& e)
{
    const int i = padAt (e.position);
    if (i < 0) return;
    page.category = i == 0 ? juce::String() : SampleLibrary::categories()[i - 1];
    page.refilter();
}

// ---- sound map
void SoundMap::rebuild()
{
    // Rank-based axes: dots spread evenly over the map whatever the library holds
    before.clear(); if (getWidth() > 60) for (auto& d : dots) if (juce::isPositiveAndBelow (d.row, (int) ids.size())) before[ids[(size_t) d.row]] = d.now;
    dots.clear(); ids = page.shown;
    const int n = (int) page.shown.size();
    auto rankOf = [&] (auto key, int salt)
    {
        std::vector<std::pair<float, int>> v;
        for (int r = 0; r < n; ++r)
        {
            const auto& e = page.all[(size_t) page.shown[(size_t) r]];
            v.push_back ({ key (e) + sbrowse::hash01 (e.path, salt) * 1e-4f, r });
        }
        std::sort (v.begin(), v.end());
        std::vector<float> out ((size_t) n, 0.5f);
        for (int i = 0; i < n; ++i) out[(size_t) v[(size_t) i].second] = n > 1 ? (float) i / (float) (n - 1) : 0.5f;
        return out;
    };
    const auto xs = rankOf ([] (const auto& e) { return e.brightness > 0 ? std::log (e.brightness) : 0.0f; }, 1);
    const auto ys = rankOf ([] (const auto& e) { return e.duration > 0 ? std::log (e.duration) : 0.0f; }, 2);
    const auto a = plotArea();
    for (int r = 0; r < n; ++r)
    {
        const auto& e = page.all[(size_t) page.shown[(size_t) r]];
        const float x = juce::jlimit (0.0f, 1.0f, 0.04f + 0.92f * xs[(size_t) r] + (sbrowse::hash01 (e.path, 3) - 0.5f) * 0.05f);
        const float y = juce::jlimit (0.0f, 1.0f, 0.04f + 0.92f * ys[(size_t) r] + (sbrowse::hash01 (e.path, 4) - 0.5f) * 0.05f);
        Dot d { { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() }, r, sbrowse::categoryColour (e.category) }; d.seed = sbrowse::hash01 (e.path, 9) * 6.28f;
        // dots travel to their new place; new ones come out of the middle
        const auto it = before.find (page.shown[(size_t) r]); d.now = it != before.end() && a.contains (it->second) ? it->second : a.getCentre() + juce::Point<float> (std::cos (d.seed), std::sin (d.seed)) * 20.0f; dots.push_back (d);
    }
    hover = -1; settle = 1;
    repaint();
}

void SoundMap::timerCallback()
{
    if (! isShowing()) return;
    clock += 1.0f / 30; const float l = juce::jlimit (0.0f, 1.0f, page.proc.outputLevel.load() * 1.5f); level += (l - level) * 0.4f; const bool play = page.proc.isFilePreview() && ! page.proc.isPreviewPaused();
    bool go = false;
    if (settle > 0) { settle = std::max (0.0f, settle - 0.03f); for (auto& d : dots) d.now += (d.p - d.now) * (0.10f + 0.10f * std::abs (std::sin (d.seed))); if (settle <= 0) for (auto& d : dots) d.now = d.p; go = true; }
    for (auto& r : rings) r.second += 0.028f; rings.erase (std::remove_if (rings.begin(), rings.end(), [] (auto& r) { return r.second >= 1; }), rings.end());
    if (play && ++beat % 9 == 0) for (auto& d : dots) if (auto* e = page.entryForRow (d.row); e != nullptr && e->path == page.playing) { rings.push_back ({ d.now, 0.0f }); break; }
    if (go || play || ! rings.empty() || page.lib->scanning() || (dots.size() < 700 && isMouseOver())) repaint();
}

int SoundMap::dotAt (juce::Point<float> p) const
{
    int best = -1; float bestD = 12.0f * 12.0f;
    for (auto& d : dots) { const float dd = d.p.getDistanceSquaredFrom (p); if (dd < bestD) { bestD = dd; best = d.row; } }
    return best;
}

void SoundMap::mouseMove (const juce::MouseEvent& e)
{
    const int h = dotAt (e.position);
    if (h == hover) return;
    hover = h;
    repaint();
    page.list.repaint();
    const auto now = juce::Time::getMillisecondCounter();
    if (h >= 0 && page.autoPlay.getToggleState() && now - lastPlay > 70) { lastPlay = now; page.audition (h); }
}

void SoundMap::mouseDown (const juce::MouseEvent& e)
{
    const int h = dotAt (e.position);
    if (h < 0) return;
    page.list.selectRow (h);
    page.list.scrollToEnsureRowIsOnscreen (h);
}

void SoundMap::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    Theme::metalPanel (g, *this, b, Colours::panel);
    auto glass = Theme::crt (g, b.reduced (8).withTrimmedTop (22));
    Theme::labelPlate (g, { 14.0f, 6.0f, b.getWidth() - 28.0f, 19.0f }, T ("Sound-Karte"), Colours::import);
    const auto a = plotArea();
    // grid + axis captions
    g.setColour (Colours::phosphor.withAlpha (0.10f));
    for (int i = 1; i < 6; ++i) { g.fillRect (a.getX() + a.getWidth() * i / 6.0f, a.getY(), 1.0f, a.getHeight()); g.fillRect (a.getX(), a.getY() + a.getHeight() * i / 6.0f, a.getWidth(), 1.0f); }
    g.setColour (Colours::phosphor.withAlpha (0.55f)); g.setFont (Theme::mono (12.0f));
    g.drawText (T ("DUNKEL"), (int) glass.getX() + 10, (int) glass.getBottom() - 20, 80, 14, juce::Justification::left);
    g.drawText (T ("HELL"), (int) glass.getRight() - 90, (int) glass.getBottom() - 20, 80, 14, juce::Justification::right);
    g.drawText (T ("LANG"), (int) glass.getX() + 10, (int) glass.getY() + 6, 80, 14, juce::Justification::left);
    g.drawText (T ("KURZ"), (int) glass.getX() + 10, (int) glass.getBottom() - 36, 80, 14, juce::Justification::left);
    const int sel = page.list.getSelectedRow();
    if (page.lib->scanning())
    {
        // radar while the folders are being read
        const auto c = glass.getCentre(); const float R = glass.getWidth() * 0.62f, an = clock * 1.6f; juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (glass.toNearestInt());
        for (int k = 0; k < 14; ++k) { juce::Path p; p.addPieSegment (juce::Rectangle<float> (2 * R, 2 * R).withCentre (c), an - 0.05f * (float) (k + 1), an - 0.05f * (float) k, 0); g.setColour (Colours::phosphor.withAlpha (0.16f * (1 - (float) k / 14))); g.fillPath (p); } for (float q : { 0.33f, 0.66f, 1.0f }) { g.setColour (Colours::phosphor.withAlpha (0.12f)); g.drawEllipse (juce::Rectangle<float> (2 * R * q, 2 * R * q).withCentre (c), 1.0f); }
    }
    // the chosen sound is tied to its nearest relatives
    if (juce::isPositiveAndBelow (sel, (int) dots.size()))
    {
        const auto& me = dots[(size_t) sel]; std::vector<std::pair<float, int>> near; for (int i = 0; i < (int) dots.size(); ++i) if (i != sel && dots[(size_t) i].c == me.c) near.push_back ({ dots[(size_t) i].p.getDistanceSquaredFrom (me.p), i });
        const size_t k = std::min<size_t> (5, near.size()); std::partial_sort (near.begin(), near.begin() + (long) k, near.end()); for (size_t i = 0; i < k; ++i) { g.setColour (me.c.withAlpha (0.55f - 0.08f * (float) i)); g.drawLine ({ me.now, dots[(size_t) near[i].second].now }, 1.2f); }
    }
    for (auto& [p, age] : rings) { const float d = 14 + 90 * age; g.setColour (Colours::phosphor.withAlpha (0.55f * (1 - age))); g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (p), 1.8f * (1 - age) + 0.4f); }
    const bool calm = dots.size() > 700;
    for (auto& d : dots)
    {
        const auto q = calm ? d.now : d.now + juce::Point<float> (std::sin (clock * 0.8f + d.seed), std::cos (clock * 0.7f + d.seed * 1.7f)) * 1.3f;
        if (! calm) { g.setColour (d.c.withAlpha (0.25f)); g.fillEllipse (juce::Rectangle<float> (16, 16).withCentre (q)); }
        g.setColour (d.c.brighter (0.2f)); g.fillEllipse (juce::Rectangle<float> (calm ? 6.0f : 8.0f, calm ? 6.0f : 8.0f).withCentre (q));
    }
    for (int k : { hover, sel })
        if (juce::isPositiveAndBelow (k, (int) dots.size()))
        {
            const auto& d = dots[(size_t) k];
            const float big = 26 + 22 * (k == sel ? level : 0.0f); g.setColour (d.c.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (big, big).withCentre (d.now));
            g.setColour (juce::Colour (0xffe9f3ef)); g.drawEllipse (juce::Rectangle<float> (15, 15).withCentre (d.now), 1.6f);
            if (auto* e = page.entryForRow (k))
            {
                g.setFont (Theme::browser (14.0f, true));
                const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), e->name) + 14;
                auto lab = juce::Rectangle<float> (tw, 20).withPosition (d.p.translated (12, -26));
                if (lab.getRight() > glass.getRight() - 4) lab.setX (d.p.x - 12 - tw);
                if (lab.getY() < glass.getY() + 4) lab.setY (d.p.y + 8);
                g.setColour (Colours::shadow.withAlpha (0.85f)); g.fillRoundedRectangle (lab, 3);
                g.setColour (d.c); g.drawRoundedRectangle (lab, 3, 1.0f);
                g.setColour (juce::Colour (0xffe9f3ef)); g.drawText (e->name, lab.toNearestInt(), juce::Justification::centred);
            }
        }
    Theme::crtOverlay (g, glass);
}

// =====================================================================================
class EchoformEditor::Content : public juce::Component, public juce::DragAndDropContainer
{
public:
    enum Page { pLibrary, pSynth, pBass, pSampler, pImport, pFinder, pFx };
    Content (EchoformProcessor& p)
        : proc (p), libraryPage (p), synthPage (p), bassPage (p), samplerPage (p), importPage (p),
          finderPage (p, [this] (int i) { showPage (i); }), fxPage (p, p.apvts),
          keyboard (p),
          scaleOn (p.apvts, *findDef ("scaleOn"), Colours::synth), scaleRoot (p.apvts, *findDef ("scaleRoot"), Colours::synth),
          scaleType (p.apvts, *findDef ("scaleType"), Colours::synth), scaleMode (p.apvts, *findDef ("scaleMode"), Colours::synth)
    {
        const char* names[] = { "Library", "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" };
        const juce::Colour cols[] = { Colours::amber, Colours::synth, Colours::sampler, Colours::sampler, Colours::import, Colours::fx, Colours::fx };
        for (int i = 0; i < juce::numElementsInArray (names); ++i)
        {
            if (i == pLibrary) { tabs.add (nullptr); continue; }          // the library opens with the cell monitor beside the logo
            auto* b = new DropTab (T (names[i])); tabs.add (b); b->onHover = [this, i] { showPage (i); };
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, cols[i]);
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
        }
        addAndMakeVisible (libraryKey); libraryKey.setRadioGroupId (77); libraryKey.onClick = [this] { showPage (pLibrary); };
        // power keys: which modules sound when a key is played (by default only the synth)
        powers.add (new ModulePower (p.apvts, "synthOn", Colours::synth, T ("Synth")));
        powers.add (new ModulePower (p.apvts, "bassOn", Colours::sampler, T ("Bass-Labor")));
        powers.add (new ModulePower (p.apvts, "smpOn", Colours::sampler, T ("Sampler")));
        for (auto* pw : powers) addAndMakeVisible (pw);
        pages = { &libraryPage, &synthPage, &bassPage, &samplerPage, &importPage, &finderPage, &fxPage };
        for (auto* pg : pages) addChildComponent (pg);
        importPage.onSentToSampler = [this] { showPage (pSampler); };
        auto toPads = [this] { proc.stopPreview(); proc.setParamValue ("smpKit", 1); samplerPage.showMode(); showPage (pSampler); auto& d = samplerPage.drums; int i = d.grid.selected; if (proc.pad (i).smp != nullptr) i = proc.freePad (i); if (i >= 0) { d.banks[i / 16]->setToggleState (true, juce::dontSendNotification); d.grid.setBank (i / 16); } return i; };
        libraryPage.onToPad = [this, toPads] (const juce::String& id) { const int i = toPads(); if (i >= 0) samplerPage.drums.grid.loadPresets ({ id }, i); };
        libraryPage.onToBass = [this] (const juce::String& id) { juce::SharedResourcePointer<PresetLibrary> lib; if (auto* p = lib->find (id)) { const PresetInfo info (*p); if (proc.applyLibraryBass (info)) showPage (pBass); } };
        finderPage.onToPads = [this, toPads] (const juce::StringArray& f) { const int i = toPads(); if (i >= 0) samplerPage.drums.grid.loadFiles (f, i); };
        samplerPage.drums.grid.finderFiles = [this] { return finderPage.selectedFiles(); };
        proc.onKitChanged = [this] { samplerPage.drums.changed(); };
        finderPage.onImport = [this] (const juce::File& f) { showPage (pImport); importPage.load (f); };
        for (auto* c : std::initializer_list<juce::Component*> { &scaleOn, &scaleRoot, &scaleType, &scaleMode }) addAndMakeVisible (c);

        // ---- header
        title.setText ({}, juce::dontSendNotification);   // the CELL logo is painted in paint()
        addAndMakeVisible (presetDisplay);
        presetDisplay.setTooltip (T ("Geladener Sound. Ein Klick öffnet die Library, der Stern merkt den Sound als Favorit."));
        presetDisplay.onOpen = [this] { showPage (pLibrary); };
        prevButton.onClick = [this] { libraryPage.step (-1); };
        nextButton.onClick = [this] { libraryPage.step (1); };
        saveButton.onClick = [this] { showPage (pLibrary); libraryPage.openSavePanel(); };
        mutateAmount.setSliderStyle (juce::Slider::LinearHorizontal);
        mutateAmount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        mutateAmount.setRange (0.02, 1.0); mutateAmount.setValue (0.25);
        mutateAmount.setColour (juce::Slider::trackColourId, Colours::synth);
        mutateAmount.setColour (juce::Slider::backgroundColourId, Colours::panelHi);
        mutateAmount.setColour (juce::Slider::thumbColourId, Colours::text);
        mutateAmount.setTooltip (T ("Stärke der Mutation"));
        mutateButton.setTooltip (T ("Verändert den aktuellen Klang zufällig – je nach Stärke dezent oder radikal."));
        mutateButton.onClick = [this] { proc.mutate ((float) mutateAmount.getValue()); auditionC(); };
        randomButton.setTooltip (T ("Erzeugt einen komplett neuen Zufallsklang."));
        randomButton.onClick = [this] { proc.randomize(); auditionC(); };
        undoButton.onClick = [this] { proc.undo(); };
        crtButton.setClickingTogglesState (true);
        crtButton.setColour (juce::TextButton::buttonOnColourId, Colours::import);
        crtButton.setTooltip (T ("Röhren-Darstellung: leicht gewölbtes Bild mit Rauschen wie bei einem alten Fernseher (an/aus). Rechtsklick: wie viel sich bewegt."));
        crtButton.addMouseListener (this, false);
        crtButton.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isPopupMenu()) return; if (onCrtChanged) onCrtChanged (crtButton.getToggleState()); };
        addAndMakeVisible (crtButton);
        for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &saveButton, &mutateAmount, &mutateButton, &randomButton, &undoButton, &meter, &keyboard })
            addAndMakeVisible (c);
        keyboard.setAvailableRange (24, 108);
        keyboard.setOctaveForMiddleC (3);   // Cubase/Yamaha convention: C3 = MIDI 60
        proc.onPresetLoaded = [this] { libraryPage.syncToProcessor(); presetDisplay.repaint(); };
        showPage (pSynth);
        keyboard.checkScale();
    }
    ~Content() override { proc.onPresetLoaded = nullptr; proc.onKitChanged = nullptr; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.originalComponent != &crtButton || ! e.mods.isPopupMenu() || onCrtMenu == nullptr) return;
        juce::PopupMenu m; const int now = proc.apvts.state.getProperty ("crtFx", 2); m.addSectionHeader (T ("Bewegung im Röhrenbild")); m.addItem (3, T ("Voll: Rauschen, Brummbalken, Bildstörungen"), true, now == 2); m.addItem (2, T ("Dezent"), true, now == 1); m.addItem (1, T ("Stehendes Bild"), true, now == 0);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&crtButton), [this, safe = juce::Component::SafePointer<Content> (this)] (int r) { if (safe != nullptr && r > 0) onCrtMenu (r - 1); });
    }
    std::function<void (int)> onCrtMenu;

    void auditionC()
    {
        proc.audition (60, 0.8f, 0.45f);
    }

    void showPage (int i)
    {
        if (i != current && onPageChanged) onPageChanged();
        current = i;
        for (int k = 0; k < (int) pages.size(); ++k) pages[(size_t) k]->setVisible (k == i);
        if (i == pLibrary) libraryKey.setToggleState (true, juce::dontSendNotification); else tabs[i]->setToggleState (true, juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        // station wall: petrol bulkhead plates with bevels, bolts and a light falling from above
        Theme::cached (g, *this, getLocalBounds().toFloat(), "wall", [this] (juce::Graphics& g)
        {
            juce::ColourGradient wg (Colours::bg.brighter (0.22f), 0, 56, Colours::wallLo.darker (0.15f), 0, (float) getHeight(), false);
            g.setGradientFill (wg); g.fillAll();
            const int pw = 240, ph = 250;
            juce::Random rnd (7);
            for (int y = 56; y < getHeight(); y += ph)
                for (int x = 0; x < getWidth(); x += pw)
                {
                    auto pl = juce::Rectangle<float> ((float) x + 2, (float) y + 2, (float) pw - 4, (float) ph - 4);
                    g.setColour (Colours::ink.withAlpha (0.28f)); g.drawRect (pl.expanded (1.5f), 1.5f);   // seam
                    g.setColour (juce::Colours::white.withAlpha (0.10f));
                    g.fillRect (pl.withHeight (2.0f)); g.fillRect (pl.withWidth (2.0f));
                    g.setColour (juce::Colour (0xff1a2240).withAlpha (0.2f));
                    g.fillRect (pl.withTop (pl.getBottom() - 3.0f)); g.fillRect (pl.withLeft (pl.getRight() - 3.0f));
                    // recessed inner panel on some plates
                    if (rnd.nextFloat() < 0.5f)
                    {
                        auto in = pl.reduced (26, 30);
                        g.setColour (juce::Colour (0xff1a2240).withAlpha (0.18f)); g.fillRect (in);
                        g.setColour (juce::Colour (0xff1a2240).withAlpha (0.35f)); g.fillRect (in.withHeight (2.0f)); g.fillRect (in.withWidth (2.0f));
                        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRect (in.withTop (in.getBottom() - 2.0f)); g.fillRect (in.withLeft (in.getRight() - 2.0f));
                    }
                    for (auto c : { pl.getTopLeft().translated (9, 9), pl.getTopRight().translated (-9, 9), pl.getBottomLeft().translated (9, -9), pl.getBottomRight().translated (-9, -9) })
                    {
                        g.setColour (Colours::ink.withAlpha (0.5f)); g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (c.translated (0.8f, 1.0f)));
                        g.setColour (Colours::bg.brighter (0.35f)); g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre (c));
                        g.setColour (Colours::bg.darker (0.3f)); g.fillEllipse (juce::Rectangle<float> (3, 3).withCentre (c.translated (0.6f, 0.6f)));
                    }
                }
            // pool of light from the ceiling and a cool shadow towards the floor
            juce::ColourGradient lg (juce::Colour (0xfff2e8d2).withAlpha (0.14f), getWidth() * 0.5f, 40.0f,
                                     juce::Colours::transparentWhite, getWidth() * 0.5f, getHeight() * 0.75f, true);
            g.setGradientFill (lg); g.fillRect (getLocalBounds().withTrimmedTop (56));
            Theme::grain (g, getLocalBounds().toFloat(), 0.12f);
            Theme::grime (g, getLocalBounds().toFloat(), 0.7f, 3);
            // dark streaks running down the wall below bolts and seams
            juce::Random rs (11);
            for (int i = 0; i < 40; ++i)
            {
                const float x = rs.nextFloat() * getWidth(), y = 56 + rs.nextFloat() * getHeight(), len = 30 + rs.nextFloat() * 120;
                juce::ColourGradient st (juce::Colour (0xff10181c).withAlpha (0.10f + rs.nextFloat() * 0.08f), x, y, juce::Colours::transparentBlack, x, y + len, false);
                g.setGradientFill (st); g.fillRect (x, y, 1.0f + rs.nextFloat() * 2.5f, len);
            }
        });

        // header console: night-blue strip with 80s tri-stripes in the colour of the open page
        const juce::Colour cols[] = { Colours::amber, Colours::synth, Colours::sampler, Colours::sampler, Colours::import, Colours::fx, Colours::fx };
        const auto hdr = juce::Rectangle<float> (0, 0, (float) getWidth(), 56);
        Theme::cached (g, *this, hdr.withHeight (58), "header" + juce::String (current), [&] (juce::Graphics& g)
        {
        juce::ColourGradient hg (Colours::shadow.interpolatedWith (Theme::ambient, 0.35f).brighter (0.1f), 0, 0, Colours::shadow.interpolatedWith (Theme::ambient, 0.2f).darker (0.15f), 0, 50, false);
        g.setGradientFill (hg); g.fillRect (hdr);
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (hdr.withHeight (1.5f));
        g.setColour (juce::Colour (0xff5a6aa8).withAlpha (0.25f)); g.fillRect (hdr.withHeight (16.0f).withY (2.0f));
        Theme::grain (g, hdr, 0.12f);
        Theme::grime (g, hdr, 0.4f, 9);
        g.setColour (Colours::ink); g.fillRect (hdr.withTop (50));
        Theme::stripes (g, { 0.0f, 50.0f, hdr.getWidth(), 7.0f }, { cols[current], Colours::amber, Colours::import });
        Theme::rivet (g, { 7, 8 }, 2.6f); Theme::rivet (g, { 7, 42 }, 2.6f);
        Theme::rivet (g, { hdr.getRight() - 7, 8 }, 2.6f); Theme::rivet (g, { hdr.getRight() - 7, 42 }, 2.6f);

        // logo: chunky italic lettering with a neon offset and ink outline
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (juce::FontOptions (43.0f, juce::Font::bold)).withHorizontalScale (1.08f).withExtraKerningFactor (0.04f), "CELL", 14.0f, 37.0f);
            juce::Path logo; ga.createPath (logo);
            logo.applyTransform (juce::AffineTransform::shear (-0.18f, 0.0f).translated (6.0f, 0.0f));
            g.setColour (Colours::import); g.fillPath (logo, juce::AffineTransform::translation (4.0f, 3.0f));
            g.setColour (cols[current]); g.fillPath (logo, juce::AffineTransform::translation (2.0f, 1.5f));
            g.setColour (Colours::cream); g.fillPath (logo);
            g.setColour (Colours::ink); g.strokePath (logo, juce::PathStrokeType (1.4f));
            g.setColour (Colours::phosphor.withAlpha (0.85f)); g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText (T ("BIO-SYNTH-LABOR"), 20, 40, 130, 10, juce::Justification::left);
            g.setColour (Colours::cream); g.setFont (juce::FontOptions (10.5f, juce::Font::bold)); g.drawText ("REDLINE", 118, 13, 46, 11, juce::Justification::left); g.setColour (cols[current]); g.drawText ("RIG", 118, 24, 46, 11, juce::Justification::left);
        }
        });
        // keyboard shelf
        Theme::metalPanel (g, *this, scaleStrip.toFloat().expanded (0, 1), Colours::panel, false);
        g.setColour (Colours::text); g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (T ("KLAVIATUR"), scaleStrip.getX() + 14, scaleStrip.getY(), 80, scaleStrip.getHeight(), juce::Justification::centredLeft);
        Theme::vents (g, { (float) scaleStrip.getRight() - 200, (float) scaleStrip.getY() + 10, 50.0f, 14.0f }, 7);
        // coiled cable from the shelf into the keyboard
        Theme::coiledCable (g, { (float) scaleStrip.getRight() - 40, (float) scaleStrip.getY() + 6 },
                               { (float) scaleStrip.getRight() - 140, (float) scaleStrip.getCentreY() + 2 }, Colours::synth.darker (0.15f), 4.0f);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // one light, one grain, one atmosphere over wall and consoles alike, so the whole scene reads as a single painting
        Theme::cached (g, *this, getLocalBounds().toFloat(), "room", [this] (juce::Graphics& g) { paintRoomLight (g); });
    }

    void paintRoomLight (juce::Graphics& g) const
    {
        const auto b = getLocalBounds().toFloat();
        juce::ColourGradient room (juce::Colour (0xfffff4dc).withAlpha (0.05f), 0.0f, 56.0f, Theme::ambient.darker (0.5f).withAlpha (0.16f), 0.0f, b.getBottom(), false);
        g.setGradientFill (room); g.fillRect (b.withTrimmedTop (56));
        g.setColour (Theme::ambient.withAlpha (0.07f)); g.fillRect (b.withTrimmedTop (56));
        Theme::grain (g, b, 0.05f);
        juce::ColourGradient v (juce::Colours::transparentBlack, b.getCentreX(), b.getCentreY() * 0.9f,
                                juce::Colour (0xff0c1024).withAlpha (0.30f), 0.0f, 0.0f, true);
        g.setGradientFill (v); g.fillRect (b);
        juce::ColourGradient pk (Colours::synth.withAlpha (0.06f), 0.0f, b.getBottom(), juce::Colours::transparentBlack, b.getWidth() * 0.4f, b.getBottom() - 300.0f, true);
        g.setGradientFill (pk); g.fillRect (b);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto header = r.removeFromTop (56).reduced (16, 8);
        title.setBounds (header.removeFromLeft (170).withTrimmedBottom (12));
        header.removeFromLeft (40);
        prevButton.setBounds (header.removeFromLeft (32)); header.removeFromLeft (4);
        presetDisplay.setBounds (header.removeFromLeft (200)); header.removeFromLeft (4);
        nextButton.setBounds (header.removeFromLeft (32)); header.removeFromLeft (8);
        saveButton.setBounds (header.removeFromLeft (92)); header.removeFromLeft (16);
        mutateAmount.setBounds (header.removeFromLeft (90)); header.removeFromLeft (6);
        mutateButton.setBounds (header.removeFromLeft (96)); header.removeFromLeft (6);
        randomButton.setBounds (header.removeFromLeft (76)); header.removeFromLeft (6);
        undoButton.setBounds (header.removeFromLeft (84));
        meter.setBounds (header.removeFromRight (84).withSizeKeepingCentre (84, 40));
        header.removeFromRight (8);
        crtButton.setBounds (header.removeFromRight (82).withSizeKeepingCentre (82, 34));

        keyboard.setBounds (r.removeFromBottom (76));
        keyboard.setLowestVisibleKey (24);
        keyboard.setKeyWidth ((float) keyboard.getWidth() / 49.0f);
        scaleStrip = r.removeFromBottom (34);
        {
            // compact one-line controls (labels hidden by height)
            auto sr = scaleStrip.reduced (8, 3).withTrimmedLeft (80);
            for (auto* c : { &scaleOn, &scaleRoot, &scaleType, &scaleMode }) c->compact = true;
            scaleOn.setBounds (sr.removeFromLeft (110)); sr.removeFromLeft (8);
            scaleRoot.setBounds (sr.removeFromLeft (80)); sr.removeFromLeft (8);
            scaleType.setBounds (sr.removeFromLeft (170)); sr.removeFromLeft (8);
            scaleMode.setBounds (sr.removeFromLeft (200));
        }
        r.removeFromBottom (6);
        auto tabRow = r.removeFromTop (40).reduced (8, 6);
        { const int w = (tabRow.getWidth() - 5 * 7) / 6; for (auto* b : tabs) if (b != nullptr) { b->setBounds (tabRow.removeFromLeft (w)); tabRow.removeFromLeft (7); } }
        libraryKey.setBounds (149, 2, 72, 48);
        for (int i = 0; i < powers.size(); ++i)
        {
            auto tb = tabs[pSynth + i]->getBounds();
            powers[i]->setBounds (juce::Rectangle<int> (24, 24).withCentre ({ tb.getRight() - 17, tb.getCentreY() }));
        }
        r = r.reduced (8, 2);
        for (auto* pg : pages) pg->setBounds (r);
    }

    void poll()
    {
        meter.setLevel (proc.outputLevel.load());
        keyboard.checkScale();
        if (current == pSampler) samplerPage.poll();
        if (current == pBass) bassPage.poll();
        importPage.poll(); if (current == pFinder) finderPage.poll();
    }

    EchoformProcessor& proc;
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails& d, juce::StringArray& files, bool& canMove) override
    {
        if (d.description != "echoform-samples") return false;
        files = finderPage.selectedFiles(); canMove = false;
        return ! files.isEmpty();
    }

    LibraryPage libraryPage; SynthPage synthPage; BassPage bassPage; SamplerPage samplerPage; ImportPage importPage; SampleFinderPage finderPage; FxPage fxPage;
    std::vector<juce::Component*> pages;
    // a tab that opens by itself when something is dragged onto it
    struct DropTab : public juce::TextButton, public juce::DragAndDropTarget
    {
        using juce::TextButton::TextButton; std::function<void()> onHover; juce::uint32 since = 0;
        bool isInterestedInDragSource (const SourceDetails& d) override { const auto s = d.description.toString(); return s == "echoform-samples" || s.startsWith ("cell-"); }
        void itemDragEnter (const SourceDetails&) override { since = juce::Time::getMillisecondCounter(); juce::Timer::callAfterDelay (380, [safe = juce::Component::SafePointer<DropTab> (this)] { if (safe != nullptr && safe->since != 0 && safe->onHover) safe->onHover(); }); }
        void itemDragExit (const SourceDetails&) override { since = 0; }
        void itemDropped (const SourceDetails&) override { since = 0; if (onHover) onHover(); }
    };
    CellMonitor libraryKey { proc };
    juce::OwnedArray<juce::TextButton> tabs;
    juce::OwnedArray<ModulePower> powers;
    int current = 0;
    juce::Label title;
    PresetDisplay presetDisplay { proc };
    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { T ("Speichern") };
    juce::Slider mutateAmount;
    juce::TextButton mutateButton { T ("Mutieren") }, randomButton { T ("Zufall") }, undoButton { T ("Zurück") };
    juce::TextButton crtButton { T ("Röhre") };
    std::function<void (bool)> onCrtChanged;
    std::function<void()> onPageChanged;
    void setCrtButton (bool on) { crtButton.setToggleState (on, juce::dontSendNotification); }
    LevelMeter meter;
    ScaleKeyboard keyboard;
    ParamControl scaleOn, scaleRoot, scaleType, scaleMode;
    juce::Rectangle<int> scaleStrip;
};

// =====================================================================================
EchoformEditor::EchoformEditor (EchoformProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (stage);
    stage.addAndMakeVisible (*content);
    content->setBounds (0, 0, baseW, baseH);
    crt = std::make_unique<ef::CrtScreen> (stage);
    addChildComponent (*crt);
    content->onCrtChanged = [this] (bool on) { setCrt (on); };
    content->onPageChanged = [this] { if (crt != nullptr && crt->isVisible()) crt->playChannelSwitch(); };
    // switching the set on: the picture opens from a bright line (skipped in headless tests)
    if (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}).isEmpty())
        juce::Timer::callAfterDelay (60, [safe = juce::Component::SafePointer<EchoformEditor> (this)]
        {
            if (safe != nullptr && safe->crt != nullptr && safe->crt->isVisible()) safe->crt->playPowerOn();
        });
    content->onCrtMenu = [this] (int level) { proc.apvts.state.setProperty ("crtFx", level, nullptr); if (crt != nullptr) crt->setAmbient (level); };
    crt->setAmbient (juce::SystemStats::getEnvironmentVariable ("ECHOFORM_SNAPSHOTS", {}).isEmpty() ? (int) p.apvts.state.getProperty ("crtFx", 2) : 0);
    setCrt ((bool) p.apvts.state.getProperty ("crt", true));
    const double scale = (double) p.apvts.state.getProperty ("uiScale", 0.85);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 2, baseH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / baseH);
    setSize ((int) (baseW * scale), (int) (baseH * scale));
    if (p.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        enableStandaloneMidiInputs (knownMidiInputs);
    startTimerHz (25);
}

EchoformEditor::~EchoformEditor()
{
    stopTimer();
    crt = nullptr;
    content = nullptr;
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void EchoformEditor::paint (juce::Graphics& g) { g.fillAll (Colours::bg); }

void EchoformEditor::setCrt (bool on)
{
    if (! on && crt->isVisible() && isShowing())
    {
        // the set is switched off: the picture folds up, then the flat one is there
        content->setCrtButton (false); proc.apvts.state.setProperty ("crt", false, nullptr);
        crt->playPowerOff ([safe = juce::Component::SafePointer<EchoformEditor> (this)] { if (safe != nullptr && ! (bool) safe->proc.apvts.state.getProperty ("crt", true)) { safe->crt->setVisible (false); safe->repaint(); } });
        return;
    }
    const bool fresh = on && ! crt->isVisible() && isShowing();
    crt->setVisible (on); if (fresh) crt->playPowerOn();
    content->setCrtButton (on);
    proc.apvts.state.setProperty ("crt", on, nullptr);
    repaint();
}

void EchoformEditor::resized()
{
    stage.setBounds (getLocalBounds());
    crt->setBounds (getLocalBounds());
    const float scale = (float) getWidth() / (float) baseW;
    content->setTransform (juce::AffineTransform::scale (scale));
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}

void EchoformEditor::timerCallback()
{
    content->poll();
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone && ++midiScanTicks >= 50)
    {
        midiScanTicks = 0;
        enableStandaloneMidiInputs (knownMidiInputs);
    }
}

bool EchoformEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

juce::Point<int> EchoformEditor::toStage (int x, int y) const
{
    const juce::Point<int> p (x, y); return crt != nullptr && crt->isVisible() ? crt->toStage (p.toFloat()).roundToInt() : p;
}

void EchoformEditor::fileDragMove (const juce::StringArray&, int x, int y)
{
    const auto p = toStage (x, y); FileZone* zone = nullptr;
    auto* c = stage.getComponentAt (p); juce::Component* at = c;
    for (; c != nullptr && c != &stage; c = c->getParentComponent())
    {
        if (auto* z = dynamic_cast<FileZone*> (c)) { zone = z; at = c; break; }
        // held over a tab: the page opens, so a sound can be carried on to its pad
        if (auto* t = dynamic_cast<Content::DropTab*> (c)) { if (hoverTab != t) { hoverTab = t; hoverSince = juce::Time::getMillisecondCounter(); } else if (juce::Time::getMillisecondCounter() - hoverSince > 380 && t->onHover) { t->onHover(); hoverSince = juce::Time::getMillisecondCounter() + 100000; } break; }
    }
    if (dynamic_cast<Content::DropTab*> (c) == nullptr) hoverTab = nullptr;
    auto* z = dynamic_cast<juce::Component*> (zone); if (zoneOver != nullptr && zoneOver.getComponent() != z) if (auto* o = dynamic_cast<FileZone*> (zoneOver.getComponent())) o->filesOver ({}, false);
    zoneOver = z; if (zone != nullptr) zone->filesOver (at->getLocalPoint (&stage, p), true);
}

void EchoformEditor::fileDragExit (const juce::StringArray&) { if (auto* o = dynamic_cast<FileZone*> (zoneOver.getComponent())) o->filesOver ({}, false); zoneOver = nullptr; hoverTab = nullptr; }

void EchoformEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    juce::StringArray audio; for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) audio.add (f);
    if (audio.isEmpty()) return; fileDragExit (files); const juce::File f (audio[0]);
    if (content->current == Content::pSampler)
    {
        if (content->samplerPage.isKit()) { auto& grid = content->samplerPage.drums.grid; grid.takeFiles (audio, grid.getLocalPoint (&stage, toStage (x, y))); }
        else if (audio.size() > 1) { proc.setParamValue ("smpKit", 1); content->samplerPage.showMode(); content->samplerPage.drums.grid.takeFiles (audio, { -1, -1 }); }       // several files at once: that is a kit
        else content->samplerPage.load (f);
    }
    else if (content->current == Content::pBass) { juce::String err; proc.loadKickFile (f, err); }
    else { content->showPage (Content::pImport); content->importPage.load (f); }
}
