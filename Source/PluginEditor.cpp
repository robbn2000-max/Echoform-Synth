#include "PluginEditor.h"
#include "SampleLibrary.h"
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
    InfoPanel (juce::String t, juce::String b, juce::Colour a) : title (t), body (b), accent (a) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        Theme::metalPanel (g, r, Colours::panel);
        Theme::labelPlate (g, { 16.0f, 6.0f, r.getWidth() - 40.0f, 19.0f }, title, accent);
        // the text runs on a small terminal screen built into the console
        auto glass = Theme::crt (g, r.reduced (6).withTrimmedTop (22).withTrimmedBottom (0));
        g.setColour (juce::Colour (0xffd9f3ee)); g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (body, glass.toNearestInt().reduced (9, 6), juce::Justification::topLeft, 14, 1.0f);
        Theme::crtOverlay (g, glass);
    }
    juce::String title, body; juce::Colour accent;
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
          voice (T ("Stimme & Spielweise"), Colours::fx, p.apvts, { "synthOn", "voiceMode", "glide", "velSens", "bendRange", "wheelTarget", "wheelAmount", "synthChan", "synthLevel" }),
          tip (T ("Tipp"), T ("Typ „Wavetable“: „Form/Pos.“ fährt durch die Tabelle, „> Form“ moduliert die Position per Hüllkurve. Warp verbiegt die Phase. Doppelklick setzt Regler zurück; die Gruppe „Schnellzugriff“ enthält die wichtigsten Regler in Achter-Seiten (z. B. für Komplete Kontrol)."), Colours::fx)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &oscA, &oscB, &mix, &filter, &amp, &modEnv, &modTargets, &lfo, &voice, &tip })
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
        RowLayout::layout (r.removeFromTop (rowH), { { &voice, sectionWidth (6, 3) }, { &tip, 300 } });
    }
    OscHeader headA, headB; EnvelopeView ampView, modView;
    Section oscA, oscB, mix, filter, amp, modEnv, modTargets, lfo, voice;
    InfoPanel tip;
};

// =====================================================================================
class SamplerPage : public juce::Component
{
public:
    SamplerPage (EchoformProcessor& p)
        : proc (p), wave (Colours::sampler),
          play (T ("Wiedergabe"), Colours::sampler, p.apvts, { "smpOn", "smpMode", "smpRoot", "smpTune", "smpFine", "smpKeytrack", "smpReverse", "smpLoop" }),
          env (T ("Hüllkurve"), Colours::sampler, p.apvts, { "smpA", "smpD", "smpS", "smpR", "smpVel" }),
          grain (T ("Granular (Modus Granular)"), Colours::import, p.apvts, { "grainSize", "grainDensity", "grainPos", "grainScan", "grainSpray", "grainPitch", "grainWidth" }),
          mangle (T ("Verfremdung"), Colours::sampler, p.apvts, { "smpCrush", "smpDownsample", "smpDrive", "smpFltMode", "smpCutoff", "smpReso" }),
          routing (T ("Routing"), Colours::fx, p.apvts, { "smpChan", "smpKeyLow", "smpKeyHigh", "smpPan", "smpLevel" }),
          help (T ("So geht's"), T ("Sample per Drag & Drop (z. B. aus der Cubase-MediaBay) auf diese Seite ziehen oder 'Sample laden' klicken. Marker S/E begrenzen den Bereich, A/B die Loop, P die Grain-Position. Granular-Modus mit Scan 0 friert den Klang ein, negative Werte spielen rückwärts – unabhängig von der Tonhöhe."), Colours::sampler)
    {
        auto P = [&p] (const char* id) { return p.apvts.getParameter (id); };
        wave.markers = { { P ("smpStart"), Colours::sampler, "S" }, { P ("smpEnd"), Colours::sampler, "E" },
                         { P ("smpLoopStart"), Colours::fx, "A" }, { P ("smpLoopEnd"), Colours::fx, "B" },
                         { P ("grainPos"), Colours::import, "P" } };
        wave.emptyText = T ("Kein Sample geladen.\nAudiodatei hierher ziehen oder klicken.");
        wave.onEmptyClick = [this] { choose(); };
        loadButton.onClick = [this] { choose(); };
        for (auto* c : std::initializer_list<juce::Component*> { &wave, &loadButton, &play, &env, &grain, &mangle, &routing, &help })
            addAndMakeVisible (c);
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
        if (s == nullptr) { wave.setAudio (nullptr, {}); shown = nullptr; return; }
        if (s.get() == shown) return;
        shown = s.get();
        juce::String cap = s->name + "   " + juce::String (s->audio.getNumSamples() / s->sampleRate, 2) + " s   "
                         + (s->pitched ? T ("erkannter Grundton: ") + juce::MidiMessage::getMidiNoteName (s->detectedRoot, true, true, 3) : T ("kein eindeutiger Grundton"));
        wave.setAudio (&s->audio, cap);
    }
    void poll()
    {
        refresh();
        juce::Array<float> pos; proc.getSamplerPlayPositions (pos); wave.setPlayPositions (pos);
        wave.repaint();
    }
    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (230);
        loadButton.setBounds (top.removeFromRight (150).removeFromTop (40));
        top.removeFromRight (8);
        wave.setBounds (top);
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &play, sectionWidth (7, 1) }, { &env, sectionWidth (5) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &grain, sectionWidth (7) }, { &mangle, sectionWidth (5, 1) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH + 30), { { &routing, sectionWidth (4, 1) }, { &help, 560 } });
    }
    EchoformProcessor& proc;
    WaveformView wave;
    juce::TextButton loadButton { T ("Sample laden …") };
    Section play, env, grain, mangle, routing;
    InfoPanel help;
    std::unique_ptr<juce::FileChooser> chooser;
    const SampleData* shown = nullptr;
};

// =====================================================================================
class ImportPage : public juce::Component, private juce::Timer
{
public:
    ImportPage (EchoformProcessor& p) : proc (p), wave (Colours::import), progressBar (progress)
    {
        wave.emptyText = T ("Klang hierher ziehen (WAV, AIFF, FLAC, MP3 …)\noder klicken, um eine Datei zu wählen.\n\nCELL analysiert Tonhöhe, Hüllkurve und Spektrum\nund sucht dann einen Synth-Patch, der ihn nachbildet.");
        wave.onEmptyClick = [this] { choose(); };
        chooseButton.onClick = [this] { choose(); };
        listenButton.onClick = [this] { proc.previewReference(); };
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
            auto* b = results.add (new juce::TextButton());
            b->setColour (juce::TextButton::buttonOnColourId, Colours::import);
            b->setClickingTogglesState (false);
            b->onClick = [this, i] { proc.applyMatchResult (i); selected = i; updateResults (true); auditionSynth(); };
            addAndMakeVisible (b);
        }
        for (auto* c : std::initializer_list<juce::Component*> { &wave, &chooseButton, &listenButton, &toSampler, &analysis, &quality, &matchButton, &progressBar, &playMatch, &help })
            addAndMakeVisible (c);
        addChildComponent (exportMidi);
        refresh();
        updateResults (true);
    }
    ~ImportPage() override { if (auditionNote >= 0) proc.keyboardState.noteOff (1, auditionNote, 0.0f); }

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
        if (auditionNote >= 0) proc.keyboardState.noteOff (1, auditionNote, 0.0f);
        auditionNote = a.pitched ? a.midiNote : 60;
        proc.keyboardState.noteOn (1, auditionNote, 0.8f);
        startTimer (juce::jlimit (60, 8000, (int) (a.holdTime * 1000)));
    }
    void timerCallback() override
    {
        stopTimer();
        if (auditionNote >= 0) proc.keyboardState.noteOff (1, auditionNote, 0.0f);
        auditionNote = -1;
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
            b->setToggleState (i == selected, juce::dontSendNotification);
        }
    }
    void poll() { updateResults (false); listenButton.setButtonText (proc.isPreviewing() ? T ("Spielt …") : T ("Original anhören")); }
    void resized() override
    {
        auto r = getLocalBounds();
        auto left = r.removeFromLeft (r.getWidth() * 58 / 100);
        r.removeFromLeft (12);
        wave.setBounds (left.removeFromTop (260));
        left.removeFromTop (8);
        auto row = left.removeFromTop (36);
        chooseButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8);
        listenButton.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8);
        toSampler.setBounds (row.removeFromLeft (200));
        left.removeFromTop (12);
        analysisScreen = left.removeFromTop (128);
        analysis.setBounds (analysisScreen.reduced (16, 12));
        exportMidi.setBounds (left.removeFromTop (30).removeFromLeft (260));
        help.setBounds (left.withTrimmedTop (8));

        auto top = r.removeFromTop (36);
        quality.setBounds (top.removeFromLeft (180)); top.removeFromLeft (8);
        matchButton.setBounds (top);
        r.removeFromTop (8);
        progressBar.setBounds (r.removeFromTop (26));
        r.removeFromTop (12);
        for (auto* b : results) { b->setBounds (r.removeFromTop (46)); r.removeFromTop (6); }
        r.removeFromTop (6);
        playMatch.setBounds (r.removeFromTop (36));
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
    juce::TextButton chooseButton { T ("Datei wählen …") }, listenButton { T ("Original anhören") }, toSampler { T ("In den Sampler übernehmen") };
    juce::TextButton exportMidi { T ("Melodie als MIDI speichern …") };
    juce::TextButton matchButton { T ("Nachbauen") }, playMatch { T ("Nachbau anhören") };
    juce::ComboBox quality;
    juce::Label analysis;
    double progress = 0;
    juce::ProgressBar progressBar;
    juce::OwnedArray<juce::TextButton> results;
    InfoPanel help { T ("Klang-Import"), T ("1. Klang importieren – die Analyse startet automatisch.\n2. CELL rendert tausende Kandidaten-Patches und vergleicht sie spektral mit dem Original (evolutionäre Suche). Bei tonalen Klängen baut es zusätzlich eine Resynthese-Wavetable aus dem Original selbst – sie trifft Synths, Bässe und 808s am genauesten.\n3. Die besten, möglichst unterschiedlichen Ergebnisse erscheinen rechts als Varianten. Klick lädt die Variante in den Synth und spielt sie an. Die Taste mit dem erkannten Ton spielt genau diesen Ton.\nLoops und Melodien: CELL schneidet eine saubere Note heraus und baut das Instrument nach; die erkannten Noten lassen sich als MIDI-Datei speichern.\n4. Danach frei weiterformen, mutieren oder als Preset speichern (die Resynthese-Wavetable wird im Preset mitgespeichert). 'Zurück' im Kopfbereich macht das Laden rückgängig."), Colours::import };
    std::unique_ptr<juce::FileChooser> chooser;
    int lastVersion = -1, selected = -1, auditionNote = -1;
    bool autoApply = true, wasRunning = false;
};

// =====================================================================================
class FxPage : public juce::Component
{
public:
    FxPage (juce::AudioProcessorValueTreeState& s)
        : chorus (T ("Chorus"), Colours::fx, s, { "chorusMix", "chorusRate", "chorusDepth" }),
          delay (T ("Delay"), Colours::fx, s, { "delayMix", "delaySync", "delayDiv", "delayTime", "delayFb", "delayPing" }),
          reverb (T ("Hall"), Colours::fx, s, { "reverbMix", "reverbSize", "reverbDamp" }),
          master (T ("Ausgang"), Colours::fx, s, { "fxWidth", "master" }),
          sidechain (T ("Sidechain / Ducking"), Colours::import, s, { "scSource", "scTarget", "scAmount", "scThreshold", "scAttack", "scRelease", "scChan" }),
          cubase (T ("CELL in Cubase"), T ("• Instrumentenspur anlegen und 'CELL' wählen (Kategorie Synth/Sampler).\n• Synth, Bass-Labor und Sampler teilen sich diese Effekte. Für getrennte Bearbeitung in Cubase: Effekte hier auf 0 stellen und Insert-Effekte der Spur nutzen.\n• Sidechain mit Audio: Im Plug-in-Fenster von Cubase oben die Sidechain-Taste aktivieren, in der Kick-Spur bei den Sends/Routing „CELL – Sidechain“ als Ziel wählen und hier Quelle „Sidechain-Eingang“ einstellen.\n• Sidechain per MIDI: Quelle „MIDI-Trigger“ und eine MIDI-Spur auf den Trigger-Kanal (Standard 16) legen – jede Note dort duckt das Ziel, ohne zu klingen.\n• Zwei MIDI-Spuren auf dieselbe Instanz routen und Synth bzw. Sampler auf verschiedene MIDI-Kanäle legen (Seiten Synth/Sampler) – so spielst du beide getrennt.\n• Delay und LFO folgen im Sync-Modus dem Projekttempo.\n• Cubase-Presets (.vstpreset) speichern den kompletten Zustand inklusive des geladenen Samples.\n• Quick Controls: Rechtsklick in Cubase auf ein Quick-Control-Feld und beliebigen CELL-Parameter zuweisen."), Colours::fx)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &chorus, &delay, &reverb, &master, &sidechain, &cubase }) addAndMakeVisible (c);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        RowLayout::layout (r.removeFromTop (rowH), { { &chorus, sectionWidth (3) }, { &delay, sectionWidth (4, 1) + 10 }, { &reverb, sectionWidth (3) }, { &master, sectionWidth (2) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &sidechain, sectionWidth (4, 3) }, { nullptr, 300 } });
        r.removeFromTop (8);
        cubase.setBounds (r.removeFromTop (230));
    }
    Section chorus, delay, reverb, master, sidechain;
    InfoPanel cubase;
};

// =====================================================================================
class ScaleKeyboard : public juce::MidiKeyboardComponent
{
public:
    ScaleKeyboard (EchoformProcessor& p)
        : juce::MidiKeyboardComponent (p.keyboardState, horizontalKeyboard), proc (p) {}
    void checkScale()
    {
        const int sig = (proc.getParamValue ("scaleOn") > 0.5f ? 1000 : 0) + (int) proc.getParamValue ("scaleRoot") * 20 + (int) proc.getParamValue ("scaleType");
        if (sig != lastSig) { lastSig = sig; repaint(); }
    }
    bool playable (int note) const
    {
        if (lastSig < 1000) return true;
        return scaleContains ((int) proc.getParamValue ("scaleRoot"), (int) proc.getParamValue ("scaleType"), note);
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
        juce::ignoreUnused (line);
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
    }
    EchoformProcessor& proc;
    int lastSig = -1;
};

// =====================================================================================
class BassPage : public juce::Component
{
public:
    BassPage (EchoformProcessor& p)
        : proc (p),
          bassSec (T ("Bass"), Colours::sampler, p.apvts, { "bassOn", "bassMode", "bassOct", "bassShape", "bassMono", "bassGlide", "bassGlideMode", "bassBend" }),
          drop (T ("808-Pitch-Drop"), Colours::sampler, p.apvts, { "bassDrop", "bassDropTime" }),
          env (T ("Hüllkurve"), Colours::sampler, p.apvts, { "bassA", "bassDecay", "bassS", "bassR" }),
          reese (T ("Reese"), Colours::import, p.apvts, { "reeseDetune", "reeseWidth", "reeseMove" }),
          tone (T ("Filter & Verzerrung"), Colours::sampler, p.apvts, { "bassCutoff", "bassReso", "bassFltEnv", "bassDistType", "bassDrive" }),
          routing (T ("Routing"), Colours::fx, p.apvts, { "bassChan", "bassKeyLow", "bassKeyHigh", "bassLevel" }),
          kick (T ("Kick-Layer"), Colours::synth, p.apvts, { "kickOn", "kickSource", "kickTone", "kickPunch", "kickDecay", "kickClick", "kickTune", "kickLevel" }, &kickHeader, 32),
          glue (T ("Kick ↔ Bass"), Colours::synth, p.apvts, { "bassOffset", "kickDuck" }),
          info (T ("So geht's"), T ("Sub: reine Tiefbass-Welle. 808: Sub mit Pitch-Drop und langem Ausklang. Reese: vier verstimmte Sägezähne plus Sub. Die Kick startet mit jeder neuen Note; „Ducking“ lässt den Bass der Kick ausweichen, „Versatz“ setzt den Bass später ein. Glide-Noten: Im Mono-Modus gleiten überlappende Noten wie bei einer 808 (Glide-Modus „Immer“ gleitet auch bei getrennten Noten); Pitchbend biegt den Bass um bis zu ±24 Halbtöne."), Colours::sampler)
    {
        int i = 0;
        for (auto& pr : bassPresets())
        {
            auto* b = presetButtons.add (new juce::TextButton (T (pr.name)));
            b->onClick = [this, i] { proc.applyBassPreset (i); };
            addAndMakeVisible (b); ++i;
        }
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
        for (auto* c : std::initializer_list<juce::Component*> { &bassSec, &drop, &env, &reese, &tone, &routing, &kick, &glue, &info })
            addAndMakeVisible (c);
    }
    void poll()
    {
        auto k = proc.getKickSample();
        kickName.setText (k != nullptr ? T ("Sample: ") + k->name : T ("kein Kick-Sample (Synth-Kick aktiv)"), juce::dontSendNotification);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = presetArea.toFloat();
        Theme::metalPanel (g, r, Colours::panel, false);
        Theme::labelPlate (g, { r.getX() + 16.0f, r.getY() + 6.0f, r.getWidth() - 40.0f, 19.0f }, T ("Bass-Presets"), Colours::sampler);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        presetArea = r.removeFromTop (72);
        auto pb = presetArea.reduced (10, 8).withTrimmedTop (22);
        const int w = pb.getWidth() / juce::jmax (1, presetButtons.size());
        for (auto* b : presetButtons) b->setBounds (pb.removeFromLeft (w).reduced (3, 0));
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &bassSec, sectionWidth (6, 2) }, { &drop, sectionWidth (2) }, { &env, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &reese, sectionWidth (3) }, { &tone, sectionWidth (4, 1) }, { &routing, sectionWidth (3, 1) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH + 40), { { &kick, sectionWidth (7, 1) }, { &glue, sectionWidth (2) }, { &info, 240 } });
        loadKick.setBounds (0, 0, 170, kickHeader.getHeight());
        kickName.setBounds (180, 0, kickHeader.getWidth() - 180, kickHeader.getHeight());
    }
    EchoformProcessor& proc;
    juce::Component kickHeader;
    juce::TextButton loadKick { T ("Kick-Sample laden …") };
    juce::Label kickName;
    Section bassSec, drop, env, reese, tone, routing, kick, glue;
    InfoPanel info;
    juce::OwnedArray<juce::TextButton> presetButtons;
    juce::Rectangle<int> presetArea;
    std::unique_ptr<juce::FileChooser> chooser;
};

// =====================================================================================
class SampleFinderPage : public juce::Component, public juce::TableListBoxModel, private juce::Timer
{
public:
    enum Cols { cFav = 1, cName, cCat, cType, cBpm, cKey, cLen, cFolder };

    SampleFinderPage (EchoformProcessor& p, std::function<void (int)> showPageFn) : proc (p), showPage (std::move (showPageFn)), wave (Colours::fx)
    {
        search.setTextToShowWhenEmpty (T ("Suchen (Name, Ordner, Kategorie, Tonart …)"), Colours::dim);
        search.setColour (juce::TextEditor::backgroundColourId, Colours::panelHi);
        search.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        search.setColour (juce::TextEditor::textColourId, Colours::text);
        search.onTextChange = [this] { refilter(); };
        search.setJustification (juce::Justification::centredLeft);
        search.setIndents (8, 0);
        search.setFont (juce::FontOptions (14.0f));
        typeBox.addItemList ({ T ("Alle Typen"), T ("One-Shots"), T ("Loops") }, 1);
        typeBox.setSelectedId (1, juce::dontSendNotification);
        typeBox.onChange = [this] { refilter(); };
        favOnly.setButtonText (T ("Nur Favoriten"));
        favOnly.setColour (juce::ToggleButton::tickColourId, Colours::fx);
        favOnly.setColour (juce::ToggleButton::textColourId, Colours::cream);
        favOnly.onClick = [this] { refilter(); };
        autoPlay.setButtonText (T ("Auto-Vorhören"));
        autoPlay.setColour (juce::ToggleButton::tickColourId, Colours::fx);
        autoPlay.setColour (juce::ToggleButton::textColourId, Colours::cream);
        autoPlay.setToggleState (true, juce::dontSendNotification);
        folderButton.onClick = [this] { folderMenu(); };
        rescanButton.onClick = [this] { lib->rescan(); };
        status.setColour (juce::Label::textColourId, Colours::cream.withAlpha (0.8f));
        status.setFont (juce::FontOptions (12.0f));
        status.setJustificationType (juce::Justification::centredRight);

        auto& h = table.getHeader();
        const int flags = juce::TableHeaderComponent::defaultFlags;
        h.addColumn (juce::String::fromUTF8 ("\xe2\x98\x85"), cFav, 28, 28, 28, juce::TableHeaderComponent::notResizable | juce::TableHeaderComponent::sortable);
        h.addColumn ("Name", cName, 300, 80, 900, flags);
        h.addColumn ("Kategorie", cCat, 120, 60, 200, flags);
        h.addColumn ("Typ", cType, 70, 40, 100, flags);
        h.addColumn ("BPM", cBpm, 56, 40, 80, flags);
        h.addColumn ("Tonart", cKey, 60, 40, 80, flags);
        h.addColumn (T ("Länge"), cLen, 64, 40, 90, flags);
        h.addColumn ("Ordner", cFolder, 180, 60, 600, flags);
        h.setSortColumnId (cName, true);
        h.setColour (juce::TableHeaderComponent::backgroundColourId, Colours::panelHi);
        h.setColour (juce::TableHeaderComponent::textColourId, Colours::text);
        table.setModel (this);
        table.setColour (juce::ListBox::backgroundColourId, Colours::panel);
        table.setRowHeight (24);
        table.setMultipleSelectionEnabled (true);

        playButton.onClick = [this] { if (auto* e = selectedEntry()) proc.previewFile (juce::File (e->path)); };
        stopButton.onClick = [this] { proc.stopPreview(); };
        toSampler.onClick = [this] { useSelected (0); };
        toKick.onClick = [this] { useSelected (1); };
        toImport.onClick = [this] { useSelected (2); };
        reveal.onClick = [this] { if (auto* e = selectedEntry()) juce::File (e->path).revealToUser(); };
        wave.emptyText = T ("Sample auswählen");

        categoryList.setModel (&catModel);
        categoryList.setRowHeight (26);
        categoryList.setColour (juce::ListBox::backgroundColourId, Colours::panel);
        catModel.owner = this;

        for (auto* c : std::initializer_list<juce::Component*> { &search, &typeBox, &favOnly, &folderButton, &rescanButton, &status, &categoryList, &table,
                                                                   &wave, &playButton, &stopButton, &autoPlay, &toSampler, &toKick, &toImport, &reveal, &hint })
            addAndMakeVisible (c);
        hint.setColour (juce::Label::textColourId, Colours::cream.withAlpha (0.8f));
        hint.setFont (juce::FontOptions (12.0f));
        hint.setText (T ("Tipp: Zeilen direkt in eine Cubase-Spur ziehen. Doppelklick lädt in den Sampler."), juce::dontSendNotification);
        startTimerHz (4);
        timerCallback();
        if (lib->getFolders().isEmpty()) status.setText (T ("Noch keine Ordner – oben „Ordner …“ wählen."), juce::dontSendNotification);
    }

    // ---------------- data
    void timerCallback() override
    {
        if (lib->version() != libVersion) { libVersion = lib->version(); all = lib->snapshot(); refilter(); }
        status.setText (lib->getFolders().isEmpty() ? T ("Noch keine Ordner – „Ordner …“ wählen.") : lib->statusText(), juce::dontSendNotification);
    }

    void refilter()
    {
        const auto q = search.getText().trim().toLowerCase();
        juce::StringArray words; words.addTokens (q, " ", "\"");
        words.removeEmptyStrings();
        const int type = typeBox.getSelectedId();
        juce::String selPath; if (auto* e = selectedEntry()) selPath = e->path;
        shown.clear();
        catCounts.clear();
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& e = all[(size_t) i];
            if (type == 2 && e.loop) continue;
            if (type == 3 && ! e.loop) continue;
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
        table.updateContent();
        categoryList.updateContent(); categoryList.repaint();
        table.deselectAllRows();
        for (int r = 0; r < (int) shown.size(); ++r) if (all[(size_t) shown[(size_t) r]].path == selPath) { table.selectRow (r, false, true); break; }
        table.repaint();
    }

    void sortShown()
    {
        const int col = table.getHeader().getSortColumnId();
        const bool fwd = table.getHeader().isSortedForwards();
        std::stable_sort (shown.begin(), shown.end(), [&] (int ia, int ib)
        {
            const auto& a = all[(size_t) ia]; const auto& b = all[(size_t) ib];
            int c = 0;
            switch (col)
            {
                case cFav:    c = (int) b.favourite - (int) a.favourite; break;
                case cCat:    c = a.category.compareNatural (b.category); break;
                case cType:   c = (int) a.loop - (int) b.loop; break;
                case cBpm:    c = a.bpm < b.bpm ? -1 : (a.bpm > b.bpm ? 1 : 0); break;
                case cKey:    c = a.key - b.key; break;
                case cLen:    c = a.duration < b.duration ? -1 : (a.duration > b.duration ? 1 : 0); break;
                case cFolder: c = a.folder.compareNatural (b.folder); break;
                default:      c = a.name.compareNatural (b.name); break;
            }
            if (c == 0) c = a.name.compareNatural (b.name);
            return fwd ? c < 0 : c > 0;
        });
    }

    const LibEntry* selectedEntry() const
    {
        const int r = table.getSelectedRow();
        return juce::isPositiveAndBelow (r, (int) shown.size()) ? &all[(size_t) shown[(size_t) r]] : nullptr;
    }

    void useSelected (int how)
    {
        auto* e = selectedEntry(); if (e == nullptr) return;
        juce::File f (e->path); juce::String err; bool ok = true;
        if (how == 0) { ok = proc.loadSamplerFile (f, err); if (ok) showPage (2); }
        else if (how == 1) { ok = proc.loadKickFile (f, err); if (ok) showPage (1); }
        else if (onImport) onImport (f);
        if (! ok) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "CELL", err);
    }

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

    // ---------------- TableListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
    {
        g.fillAll (selected ? Colours::fx.withAlpha (0.35f) : (row % 2 ? Colours::panel : Colours::panel.brighter (0.03f)));
    }
    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
    {
        if (! juce::isPositiveAndBelow (row, (int) shown.size())) return;
        const auto& e = all[(size_t) shown[(size_t) row]];
        juce::String t;
        g.setColour (Colours::text);
        switch (col)
        {
            case cFav:    g.setColour (e.favourite ? juce::Colour (0xffffd25a) : Colours::dim.withAlpha (0.4f));
                          t = juce::String::fromUTF8 (e.favourite ? "\xe2\x98\x85" : "\xe2\x98\x86"); break;
            case cName:   t = e.name; break;
            case cCat:    g.setColour (Colours::dim); t = e.category; break;
            case cType:   g.setColour (Colours::dim); t = e.loop ? "Loop" : "One-Shot"; break;
            case cBpm:    t = e.bpm > 0 ? juce::String (e.bpm, e.bpm == std::floor (e.bpm) ? 0 : 1) : juce::String(); break;
            case cKey:    t = e.keyName(); break;
            case cLen:    g.setColour (Colours::dim); t = e.duration > 0 ? juce::String (e.duration, 2) + " s" : juce::String ("…"); break;
            case cFolder: g.setColour (Colours::dim); t = e.folder; break;
            default: break;
        }
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (t, 4, 0, w - 8, h, col == cFav ? juce::Justification::centred : juce::Justification::centredLeft, true);
    }
    void cellClicked (int row, int col, const juce::MouseEvent&) override
    {
        if (col == cFav && juce::isPositiveAndBelow (row, (int) shown.size()))
        {
            auto& e = all[(size_t) shown[(size_t) row]];
            e.favourite = ! e.favourite;
            lib->setFavourite (e.path, e.favourite);
            table.repaintRow (row);
        }
    }
    void cellDoubleClicked (int, int, const juce::MouseEvent&) override { useSelected (0); }
    void selectedRowsChanged (int) override
    {
        auto* e = selectedEntry();
        if (e == nullptr) { wave.setAudio (nullptr, {}); return; }
        std::unique_ptr<juce::AudioFormatReader> r (proc.formatManager.createReaderFor (juce::File (e->path)));
        if (r != nullptr)
        {
            const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 30));
            previewAudio.setSize ((int) juce::jlimit (1u, 2u, r->numChannels), len);
            r->read (&previewAudio, 0, len, 0, true, previewAudio.getNumChannels() > 1);
            juce::String cap = e->name + "   " + e->category + (e->bpm > 0 ? "   " + juce::String (e->bpm, 1) + " BPM" : juce::String())
                             + (e->key >= 0 ? T ("   Tonart ") + e->keyName() : juce::String());
            wave.setAudio (&previewAudio, cap);
        }
        if (autoPlay.getToggleState()) proc.previewFile (juce::File (e->path));
    }
    void sortOrderChanged (int, bool) override { sortShown(); table.updateContent(); table.repaint(); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override { return "echoform-samples"; }
    juce::StringArray selectedFiles() const
    {
        juce::StringArray f;
        for (int i = 0; i < table.getNumSelectedRows(); ++i)
        {
            const int r = table.getSelectedRow (i);
            if (juce::isPositiveAndBelow (r, (int) shown.size())) f.add (all[(size_t) shown[(size_t) r]].path);
        }
        return f;
    }

    // ---------------- category list
    struct CatModel : public juce::ListBoxModel
    {
        SampleFinderPage* owner = nullptr;
        int getNumRows() override { return SampleLibrary::categories().size() + 1; }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
        {
            const juce::String name = row == 0 ? T ("Alle") : SampleLibrary::categories()[row - 1];
            const bool sel = row == 0 ? owner->category.isEmpty() : owner->category == name;
            if (sel) { g.setColour (Colours::fx.withAlpha (0.35f)); g.fillRoundedRectangle (2, 1, (float) w - 4, (float) h - 2, 4); }
            g.setColour (Colours::text); g.setFont (juce::FontOptions (13.0f));
            g.drawText (name, 10, 0, w - 60, h, juce::Justification::centredLeft);
            int count = 0;
            if (row == 0) for (auto& [k, v] : owner->catCounts) count += v;
            else if (auto it = owner->catCounts.find (name); it != owner->catCounts.end()) count = it->second;
            g.setColour (Colours::dim); g.setFont (juce::FontOptions (11.0f));
            g.drawText (juce::String (count), w - 54, 0, 46, h, juce::Justification::centredRight);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            owner->category = row == 0 ? juce::String() : SampleLibrary::categories()[row - 1];
            owner->refilter();
        }
    };

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (34);
        search.setBounds (top.removeFromLeft (360)); top.removeFromLeft (8);
        typeBox.setBounds (top.removeFromLeft (130)); top.removeFromLeft (8);
        favOnly.setBounds (top.removeFromLeft (130)); top.removeFromLeft (8);
        folderButton.setBounds (top.removeFromLeft (120)); top.removeFromLeft (8);
        rescanButton.setBounds (top.removeFromLeft (110)); top.removeFromLeft (8);
        status.setBounds (top);
        r.removeFromTop (8);
        auto bottom = r.removeFromBottom (150);
        categoryList.setBounds (r.removeFromLeft (190)); r.removeFromLeft (8);
        table.setBounds (r);
        bottom.removeFromTop (8);
        auto buttons = bottom.removeFromRight (380);
        wave.setBounds (bottom.withTrimmedRight (8));
        auto row1 = buttons.removeFromTop (34);
        playButton.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (6);
        stopButton.setBounds (row1.removeFromLeft (80)); row1.removeFromLeft (6);
        autoPlay.setBounds (row1);
        buttons.removeFromTop (6);
        auto row2 = buttons.removeFromTop (34);
        toSampler.setBounds (row2.removeFromLeft (185)); row2.removeFromLeft (10);
        toKick.setBounds (row2);
        buttons.removeFromTop (6);
        auto row3 = buttons.removeFromTop (34);
        toImport.setBounds (row3.removeFromLeft (185)); row3.removeFromLeft (10);
        reveal.setBounds (row3);
        hint.setBounds (buttons.withTrimmedTop (4));
    }

    EchoformProcessor& proc;
    std::function<void (int)> showPage;
    std::function<void (const juce::File&)> onImport;
    juce::SharedResourcePointer<SampleLibrary> lib;
    std::vector<LibEntry> all;
    std::vector<int> shown;
    std::map<juce::String, int> catCounts;
    juce::String category;
    int libVersion = -1;
    juce::TextEditor search;
    juce::ComboBox typeBox;
    juce::ToggleButton favOnly, autoPlay;
    juce::TextButton folderButton { T ("Ordner …") }, rescanButton { T ("Neu scannen") };
    juce::Label status, hint;
    CatModel catModel;
    juce::ListBox categoryList;
    juce::TableListBox table;
    WaveformView wave;
    juce::AudioBuffer<float> previewAudio;
    juce::TextButton playButton { T ("Anhören") }, stopButton { T ("Stopp") }, toSampler { T ("In den Sampler") },
                     toKick { T ("Als Kick (Bass-Labor)") }, toImport { T ("Nachbauen (Klang-Import)") }, reveal { T ("Im Ordner zeigen") };
    std::unique_ptr<juce::FileChooser> chooser;
};

// =====================================================================================
class EchoformEditor::Content : public juce::Component, public juce::DragAndDropContainer
{
public:
    enum Page { pSynth, pBass, pSampler, pImport, pFinder, pFx };
    Content (EchoformProcessor& p)
        : proc (p), synthPage (p), bassPage (p), samplerPage (p), importPage (p),
          finderPage (p, [this] (int i) { showPage (i); }), fxPage (p.apvts),
          keyboard (p),
          scaleOn (p.apvts, *findDef ("scaleOn"), Colours::synth), scaleRoot (p.apvts, *findDef ("scaleRoot"), Colours::synth),
          scaleType (p.apvts, *findDef ("scaleType"), Colours::synth), scaleMode (p.apvts, *findDef ("scaleMode"), Colours::synth)
    {
        const char* names[] = { "Synth", "Bass-Labor", "Sampler", "Klang-Import", "Sample-Finder", "Effekte" };
        const juce::Colour cols[] = { Colours::synth, Colours::sampler, Colours::sampler, Colours::import, Colours::fx, Colours::fx };
        for (int i = 0; i < 6; ++i)
        {
            auto* b = tabs.add (new juce::TextButton (T (names[i])));
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, cols[i]);
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
        }
        pages = { &synthPage, &bassPage, &samplerPage, &importPage, &finderPage, &fxPage };
        for (auto* pg : pages) addChildComponent (pg);
        importPage.onSentToSampler = [this] { showPage (pSampler); };
        finderPage.onImport = [this] (const juce::File& f) { showPage (pImport); importPage.load (f); };
        for (auto* c : std::initializer_list<juce::Component*> { &scaleOn, &scaleRoot, &scaleType, &scaleMode }) addAndMakeVisible (c);

        // ---- header
        title.setText ({}, juce::dontSendNotification);   // the CELL logo is painted in paint()
        addAndMakeVisible (presetBox);
        presetBox.setTextWhenNothingSelected ("Preset");
        presetBox.onChange = [this] { presetChosen(); };
        rebuildPresetList();
        prevButton.onClick = [this] { stepPreset (-1); };
        nextButton.onClick = [this] { stepPreset (1); };
        saveButton.onClick = [this] { savePreset(); };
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
        for (auto* c : std::initializer_list<juce::Component*> { &prevButton, &nextButton, &saveButton, &mutateAmount, &mutateButton, &randomButton, &undoButton, &meter, &keyboard })
            addAndMakeVisible (c);
        keyboard.setAvailableRange (24, 108);
        keyboard.setOctaveForMiddleC (3);   // Cubase/Yamaha convention: C3 = MIDI 60
        proc.onPresetLoaded = [this] { syncPresetBox(); };
        showPage (0);
        syncPresetBox();
        keyboard.checkScale();
    }
    ~Content() override { proc.onPresetLoaded = nullptr; }

    void auditionC()
    {
        proc.keyboardState.noteOn (1, 60, 0.8f);
        juce::Timer::callAfterDelay (450, [safe = juce::Component::SafePointer<Content> (this)]
        {
            if (safe != nullptr) safe->proc.keyboardState.noteOff (1, 60, 0.0f);
        });
    }

    void showPage (int i)
    {
        current = i;
        for (int k = 0; k < (int) pages.size(); ++k) pages[(size_t) k]->setVisible (k == i);
        tabs[i]->setToggleState (true, juce::dontSendNotification);
        repaint();
    }

    void rebuildPresetList()
    {
        presetBox.clear (juce::dontSendNotification);
        const auto& fp = factoryPresets();
        presetBox.addSectionHeading (T ("Werkspresets"));
        for (int i = 0; i < (int) fp.size(); ++i) presetBox.addItem (T (fp[(size_t) i].name), i + 1);
        userFiles = EchoformProcessor::userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.efpreset");
        userFiles.sort();
        if (! userFiles.isEmpty())
        {
            presetBox.addSectionHeading (T ("Eigene Presets"));
            for (int i = 0; i < userFiles.size(); ++i) presetBox.addItem (userFiles[i].getFileNameWithoutExtension(), 1000 + i);
        }
    }
    void syncPresetBox() { presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification); }
    void presetChosen()
    {
        const int id = presetBox.getSelectedId();
        if (id <= 0) return;
        proc.pushUndoSnapshot();
        if (id >= 1000) proc.loadUserPreset (userFiles[id - 1000]);
        else proc.setCurrentProgram (id - 1);
    }
    void stepPreset (int d)
    {
        const int n = presetBox.getNumItems();
        if (n == 0) return;
        int idx = presetBox.indexOfItemId (presetBox.getSelectedId());
        idx = (idx + d + n) % n;
        presetBox.setSelectedItemIndex (idx, juce::sendNotification);
    }
    void savePreset()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Preset speichern"), EchoformProcessor::userPresetFolder().getChildFile ("Mein Klang.efpreset"), "*.efpreset");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [this] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == juce::File()) return;
                proc.saveUserPreset (f.withFileExtension ("efpreset"));
                rebuildPresetList();
                const int i = userFiles.indexOf (f.withFileExtension ("efpreset"));
                if (i >= 0) presetBox.setSelectedId (1000 + i, juce::dontSendNotification);
            });
    }

    void paint (juce::Graphics& g) override
    {
        // station wall: petrol bulkhead plates with bevels, bolts and a light falling from above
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
            Theme::grain (g, getLocalBounds().toFloat(), 0.07f);
        }

        // header console: night-blue strip with 80s tri-stripes in the colour of the open page
        const juce::Colour cols[] = { Colours::synth, Colours::sampler, Colours::sampler, Colours::import, Colours::fx, Colours::fx };
        auto hdr = juce::Rectangle<float> (0, 0, (float) getWidth(), 56);
        juce::ColourGradient hg (Colours::shadow.interpolatedWith (Theme::ambient, 0.35f).brighter (0.1f), 0, 0, Colours::shadow.interpolatedWith (Theme::ambient, 0.2f).darker (0.15f), 0, 50, false);
        g.setGradientFill (hg); g.fillRect (hdr);
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (hdr.withHeight (1.5f));
        g.setColour (juce::Colour (0xff5a6aa8).withAlpha (0.25f)); g.fillRect (hdr.withHeight (16.0f).withY (2.0f));
        Theme::grain (g, hdr, 0.08f);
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
        }
        // little beige monitor with living cells
        {
            auto mon = juce::Rectangle<float> (152, 5, 66, 42);
            auto glass = Theme::crt (g, mon);
            Theme::cells (g, glass, Colours::phosphor, 3, 6);
            Theme::crtOverlay (g, glass);
        }

        // keyboard shelf
        Theme::metalPanel (g, scaleStrip.toFloat().expanded (0, 1), Colours::panel, false);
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
        const auto b = getLocalBounds().toFloat();
        juce::ColourGradient room (juce::Colour (0xfffff4dc).withAlpha (0.05f), 0.0f, 56.0f, Theme::ambient.darker (0.5f).withAlpha (0.16f), 0.0f, b.getBottom(), false);
        g.setGradientFill (room); g.fillRect (b.withTrimmedTop (56));
        g.setColour (Theme::ambient.withAlpha (0.07f)); g.fillRect (b.withTrimmedTop (56));
        Theme::grain (g, b, 0.035f);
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
        presetBox.setBounds (header.removeFromLeft (230)); header.removeFromLeft (4);
        nextButton.setBounds (header.removeFromLeft (32)); header.removeFromLeft (8);
        saveButton.setBounds (header.removeFromLeft (100)); header.removeFromLeft (30);
        mutateAmount.setBounds (header.removeFromLeft (110)); header.removeFromLeft (6);
        mutateButton.setBounds (header.removeFromLeft (100)); header.removeFromLeft (8);
        randomButton.setBounds (header.removeFromLeft (80)); header.removeFromLeft (8);
        undoButton.setBounds (header.removeFromLeft (90));
        meter.setBounds (header.removeFromRight (84).withSizeKeepingCentre (84, 40));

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
        for (auto* b : tabs) { b->setBounds (tabRow.removeFromLeft (150)); tabRow.removeFromLeft (6); }
        r = r.reduced (8, 2);
        for (auto* pg : pages) pg->setBounds (r);
    }

    void poll()
    {
        meter.setLevel (proc.outputLevel.load());
        keyboard.checkScale();
        if (current == pSampler) samplerPage.poll();
        if (current == pBass) bassPage.poll();
        importPage.poll();
    }

    EchoformProcessor& proc;
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails& d, juce::StringArray& files, bool& canMove) override
    {
        if (d.description != "echoform-samples") return false;
        files = finderPage.selectedFiles(); canMove = false;
        return ! files.isEmpty();
    }

    SynthPage synthPage; BassPage bassPage; SamplerPage samplerPage; ImportPage importPage; SampleFinderPage finderPage; FxPage fxPage;
    std::vector<juce::Component*> pages;
    juce::OwnedArray<juce::TextButton> tabs;
    int current = 0;
    juce::Label title;
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { T ("Speichern") };
    juce::Slider mutateAmount;
    juce::TextButton mutateButton { T ("Mutieren") }, randomButton { T ("Zufall") }, undoButton { T ("Zurück") };
    LevelMeter meter;
    ScaleKeyboard keyboard;
    ParamControl scaleOn, scaleRoot, scaleType, scaleMode;
    juce::Rectangle<int> scaleStrip;
    juce::Array<juce::File> userFiles;
    std::unique_ptr<juce::FileChooser> chooser;
};

// =====================================================================================
EchoformEditor::EchoformEditor (EchoformProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);
    content->setBounds (0, 0, baseW, baseH);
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
    content = nullptr;
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void EchoformEditor::paint (juce::Graphics& g) { g.fillAll (Colours::bg); }

void EchoformEditor::resized()
{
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

void EchoformEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::File f (files[0]);
    if (content->current == Content::pSampler) content->samplerPage.load (f);
    else if (content->current == Content::pBass) { juce::String err; proc.loadKickFile (f, err); }
    else { content->showPage (Content::pImport); content->importPage.load (f); }
}
