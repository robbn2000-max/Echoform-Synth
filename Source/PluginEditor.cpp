#include "PluginEditor.h"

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
        g.setColour (Colours::panel); g.fillRoundedRectangle (r, 8.0f);
        g.setColour (accent); g.fillRoundedRectangle (r.withHeight (3.0f).reduced (10, 0), 1.5f);
        g.setColour (Colours::text); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (title, 12, 8, getWidth() - 24, 18, juce::Justification::left);
        g.setColour (Colours::dim); g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (body, getLocalBounds().reduced (12).withTrimmedTop (22), juce::Justification::topLeft, 12, 1.0f);
    }
    juce::String title, body; juce::Colour accent;
};

class LevelMeter : public juce::Component
{
public:
    void setLevel (float l) { const float v = juce::jlimit (0.0f, 1.2f, l); if (std::abs (v - level) > 0.005f) { level = v; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::panelHi); g.fillRoundedRectangle (r, 3);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float w = r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f);
        g.setColour (db > -1.0f ? juce::Colour (0xffff5a5a) : Colours::synth);
        g.fillRoundedRectangle (r.withWidth (w), 3);
    }
    float level = 0;
};
} // namespace

// =====================================================================================
class SynthPage : public juce::Component
{
public:
    SynthPage (juce::AudioProcessorValueTreeState& s)
        : waveA (s, "oscAWave", "oscANoise", Colours::synth), waveB (s, "oscBWave", "oscBNoise", Colours::synth),
          ampView (s, { "ampA", "ampD", "ampS", "ampR" }, Colours::synth), modView (s, { "modA", "modD", "modS", "modR" }, Colours::import),
          oscA (T ("Oszillator A"), Colours::synth, s, { "oscAWave", "oscAOct", "oscASemi", "oscAFine", "oscANoise" }, &waveA, 50),
          oscB (T ("Oszillator B"), Colours::synth, s, { "oscBWave", "oscBOct", "oscBSemi", "oscBFine", "oscBNoise" }, &waveB, 50),
          mix (T ("Mischung & FM"), Colours::synth, s, { "oscMix", "subLevel", "fmAmount", "drift" }),
          filter (T ("Filter"), Colours::synth, s, { "fltMode", "cutoff", "reso", "fltEnv", "fltKey", "fltDrive" }),
          amp (T ("Lautstärke-Hüllkurve"), Colours::synth, s, { "ampA", "ampD", "ampS", "ampR" }, &ampView, 50),
          modEnv (T ("Modulations-Hüllkurve"), Colours::import, s, { "modA", "modD", "modS", "modR" }, &modView, 50),
          modTargets (T ("Mod-Hüllkurve steuert"), Colours::import, s, { "pitchEnv", "fmEnv", "waveEnv", "mixEnv" }),
          lfo (T ("LFO"), Colours::import, s, { "lfoWave", "lfoRate", "lfoSync", "lfoDiv", "lfoPitch", "lfoFilter", "lfoAmp", "lfoDelay" }),
          voice (T ("Stimme & Spielweise"), Colours::fx, s, { "synthOn", "voiceMode", "glide", "velSens", "bendRange", "wheelTarget", "wheelAmount", "synthChan", "synthLevel" }),
          tip (T ("Tipp"), T ("Doppelklick setzt einen Regler zurück. Alle Regler sind in Cubase automatisierbar und erscheinen dort gruppiert (Synth, Sampler, Effekte). Mit dem MIDI-Kanal lassen sich Synth und Sampler aus zwei Cubase-Spuren getrennt spielen."), Colours::fx)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &oscA, &oscB, &mix, &filter, &amp, &modEnv, &modTargets, &lfo, &voice, &tip })
            addAndMakeVisible (c);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        RowLayout::layout (r.removeFromTop (rowHHeader), { { &oscA, sectionWidth (5) }, { &oscB, sectionWidth (5) }, { &mix, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowHHeader), { { &filter, sectionWidth (5, 1) }, { &amp, sectionWidth (4) }, { &modEnv, sectionWidth (4) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &modTargets, sectionWidth (4) }, { &lfo, sectionWidth (6, 2) } });
        r.removeFromTop (8);
        RowLayout::layout (r.removeFromTop (rowH), { { &voice, sectionWidth (6, 3) }, { &tip, 300 } });
    }
    WavePreview waveA, waveB; EnvelopeView ampView, modView;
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
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Echoform", err);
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
        wave.emptyText = T ("Klang hierher ziehen (WAV, AIFF, FLAC, MP3 …)\noder klicken, um eine Datei zu wählen.\n\nEchoform analysiert Tonhöhe, Hüllkurve und Spektrum\nund sucht dann einen Synth-Patch, der ihn nachbildet.");
        wave.onEmptyClick = [this] { choose(); };
        chooseButton.onClick = [this] { choose(); };
        listenButton.onClick = [this] { proc.previewReference(); };
        toSampler.onClick = [this] { proc.referenceToSampler(); if (onSentToSampler) onSentToSampler(); };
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
        analysis.setColour (juce::Label::textColourId, Colours::text);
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
        if (! proc.importReference (f, err)) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Echoform", err); return; }
        selected = -1; refresh(); updateResults (true);
        proc.startMatching (quality.getSelectedId() - 1);   // start right away
        lastVersion = -1;
    }
    void refresh()
    {
        const auto& m = proc.getReferenceMono();
        if (m.empty()) { analysis.setText (T ("Noch kein Klang importiert."), juce::dontSendNotification); return; }
        wave.setAudioMono (m, proc.getReferenceName());
        analysis.setText (proc.getReferenceAnalysis().describe(), juce::dontSendNotification);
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
                b->setButtonText (T ("Variante ") + juce::String (i + 1) + "  ·  " + juce::String (res[(size_t) i].score) + T (" % ähnlich"));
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
        analysis.setBounds (left.removeFromTop (110));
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
    void paint (juce::Graphics& g) override { juce::ignoreUnused (g); }

    std::function<void()> onSentToSampler;
    EchoformProcessor& proc;
    WaveformView wave;
    juce::TextButton chooseButton { T ("Datei wählen …") }, listenButton { T ("Original anhören") }, toSampler { T ("In den Sampler übernehmen") };
    juce::TextButton matchButton { T ("Nachbauen") }, playMatch { T ("Nachbau anhören") };
    juce::ComboBox quality;
    juce::Label analysis;
    double progress = 0;
    juce::ProgressBar progressBar;
    juce::OwnedArray<juce::TextButton> results;
    InfoPanel help { T ("Klang-Import"), T ("1. Klang importieren – die Analyse startet automatisch.\n2. Echoform rendert tausende Kandidaten-Patches und vergleicht sie spektral mit dem Original (evolutionäre Suche).\n3. Die besten, möglichst unterschiedlichen Ergebnisse erscheinen rechts als Varianten. Klick lädt die Variante in den Synth und spielt sie an.\n4. Danach frei weiterformen, mutieren oder als Preset speichern. 'Zurück' im Kopfbereich macht das Laden rückgängig."), Colours::import };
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
          master (T ("Ausgang"), Colours::fx, s, { "master" }),
          cubase (T ("Echoform in Cubase"), T ("• Instrumentenspur anlegen und 'Echoform' wählen (Kategorie Synth/Sampler).\n• Synth und Sampler teilen sich diese Effekte. Für getrennte Bearbeitung in Cubase: Effekte hier auf 0 stellen und Insert-Effekte der Spur nutzen.\n• Zwei MIDI-Spuren auf dieselbe Instanz routen und Synth bzw. Sampler auf verschiedene MIDI-Kanäle legen (Seiten Synth/Sampler) – so spielst du beide getrennt.\n• Delay und LFO folgen im Sync-Modus dem Projekttempo.\n• Cubase-Presets (.vstpreset) speichern den kompletten Zustand inklusive des geladenen Samples.\n• Quick Controls: Rechtsklick in Cubase auf ein Quick-Control-Feld und beliebigen Echoform-Parameter zuweisen."), Colours::fx)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &chorus, &delay, &reverb, &master, &cubase }) addAndMakeVisible (c);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        RowLayout::layout (r.removeFromTop (rowH), { { &chorus, sectionWidth (3) }, { &delay, sectionWidth (4, 1) + 10 }, { &reverb, sectionWidth (3) }, { &master, sectionWidth (1) } });
        r.removeFromTop (8);
        cubase.setBounds (r.removeFromTop (170));
    }
    Section chorus, delay, reverb, master;
    InfoPanel cubase;
};

// =====================================================================================
class EchoformEditor::Content : public juce::Component
{
public:
    Content (EchoformProcessor& p)
        : proc (p), synthPage (p.apvts), samplerPage (p), importPage (p), fxPage (p.apvts),
          keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        const char* names[] = { "Synth", "Sampler", "Klang-Import", "Effekte" };
        const juce::Colour cols[] = { Colours::synth, Colours::sampler, Colours::import, Colours::fx };
        for (int i = 0; i < 4; ++i)
        {
            auto* b = tabs.add (new juce::TextButton (T (names[i])));
            b->setRadioGroupId (77);
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, cols[i]);
            b->onClick = [this, i] { showPage (i); };
            addAndMakeVisible (b);
        }
        pages = { &synthPage, &samplerPage, &importPage, &fxPage };
        for (auto* pg : pages) addChildComponent (pg);
        importPage.onSentToSampler = [this] { showPage (1); };

        // ---- header
        title.setText ("ECHOFORM", juce::dontSendNotification);
        title.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, Colours::text);
        addAndMakeVisible (title);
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
        g.fillAll (Colours::bg);
        g.setColour (Colours::panel); g.fillRect (0, 0, getWidth(), 56);
        const juce::Colour cols[] = { Colours::synth, Colours::sampler, Colours::import, Colours::fx };
        g.setColour (cols[current]); g.fillRect (0, 55, getWidth(), 2);
        g.setColour (Colours::dim); g.setFont (juce::FontOptions (11.0f));
        g.drawText (T ("Synth · Sampler · Klang-Import"), 16, 36, 220, 14, juce::Justification::left);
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
        meter.setBounds (header.removeFromRight (110).withSizeKeepingCentre (110, 10));

        keyboard.setBounds (r.removeFromBottom (76));
        keyboard.setLowestVisibleKey (24);
        keyboard.setKeyWidth ((float) keyboard.getWidth() / 49.0f);
        r.removeFromBottom (6);
        auto tabRow = r.removeFromTop (40).reduced (8, 6);
        for (auto* b : tabs) { b->setBounds (tabRow.removeFromLeft (150)); tabRow.removeFromLeft (6); }
        r = r.reduced (8, 2);
        for (auto* pg : pages) pg->setBounds (r);
    }

    void poll()
    {
        meter.setLevel (proc.outputLevel.load());
        if (current == 1) samplerPage.poll();
        importPage.poll();
    }

    EchoformProcessor& proc;
    SynthPage synthPage; SamplerPage samplerPage; ImportPage importPage; FxPage fxPage;
    std::vector<juce::Component*> pages;
    juce::OwnedArray<juce::TextButton> tabs;
    int current = 0;
    juce::Label title;
    juce::ComboBox presetBox;
    juce::TextButton prevButton { "<" }, nextButton { ">" }, saveButton { T ("Speichern") };
    juce::Slider mutateAmount;
    juce::TextButton mutateButton { T ("Mutieren") }, randomButton { T ("Zufall") }, undoButton { T ("Zurück") };
    LevelMeter meter;
    juce::MidiKeyboardComponent keyboard;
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

void EchoformEditor::timerCallback() { content->poll(); }

bool EchoformEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

void EchoformEditor::filesDropped (const juce::StringArray& files, int, int)
{
    juce::File f (files[0]);
    if (content->current == 1) content->samplerPage.load (f);
    else { content->showPage (2); content->importPage.load (f); }
}
