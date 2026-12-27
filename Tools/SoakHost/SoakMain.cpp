// CELL Dauertest-Host
// Lädt das fertige CELL.vst3 über die echte VST3-Schnittstelle (wie eine DAW) und
// quält es stundenlang: mehrere Instanzen, Echtzeit-Takt, zufällige MIDI-Spuren,
// Automation, Tempo/Transport, Preset- und State-Wechsel, Puffer-/Sampleraten-Wechsel,
// Offline-Export-Phasen, Editor öffnen/schließen, Instanzen löschen und neu anlegen.
// Gemessen werden NaN/Inf, Pegelexplosionen, hängende Noten, State-Treue,
// Rechenzeit pro Block (Last/Aussetzer) und der Speicherverlauf.
//
// Aufruf: CellSoak <Pfad/CELL.vst3> [--minutes N] [--instances N] [--out DIR] [--no-editor] [--seed N]

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <iostream>
#include <thread>
#include <mutex>
#include <random>
#include <chrono>
#include <deque>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>

#if JUCE_MAC
 #include <mach/mach.h>
 #include <pthread/qos.h>
#endif

using Clock = std::chrono::steady_clock;

static double rssMB()
{
   #if JUCE_MAC
    mach_task_basic_info info; mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info (mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t) &info, &n) == KERN_SUCCESS)
        return info.resident_size / (1024.0 * 1024.0);
    return 0;
   #elif JUCE_LINUX
    long pages = 0, rss = 0;
    if (auto* f = std::fopen ("/proc/self/statm", "r")) { if (std::fscanf (f, "%ld %ld", &pages, &rss) != 2) rss = 0; std::fclose (f); }
    return rss * (double) sysconf (_SC_PAGESIZE) / (1024.0 * 1024.0);
   #else
    return 0;
   #endif
}

struct Config { double sr; int block; bool offline; };

static const Config kConfigs[] = {
    { 48000, 256, false }, { 44100, 512, false }, { 48000, 64, false }, { 96000, 512, false },
    { 44100, 128, false }, { 88200, 1024, false }, { 48000, 1024, false }, { 48000, 32, false },
    { 48000, 4096, true }, { 44100, 2048, false }, { 96000, 128, false } };

//==============================================================================
struct Log
{
    std::mutex m; FILE* f = nullptr; juce::StringArray problems;
    void line (const juce::String& s)
    {
        std::lock_guard<std::mutex> l (m);
        auto t = juce::Time::getCurrentTime().formatted ("%H:%M:%S ");
        std::printf ("%s%s\n", t.toRawUTF8(), s.toRawUTF8()); std::fflush (stdout);
        if (f) { std::fprintf (f, "%s%s\n", t.toRawUTF8(), s.toRawUTF8()); std::fflush (f); }
    }
    void problem (const juce::String& s)
    {
        { std::lock_guard<std::mutex> l (m); if (problems.size() < 500) problems.add (juce::Time::getCurrentTime().formatted ("%H:%M:%S ") + s); }
        line ("PROBLEM: " + s);
    }
};

//==============================================================================
struct Transport : juce::AudioPlayHead
{
    std::atomic<double> bpm { 120 }; std::atomic<bool> playing { true };
    std::atomic<int64_t> samples { 0 }; std::atomic<double> sr { 48000 };
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        const auto s = samples.load(); const double secs = s / sr.load();
        p.setTimeInSamples (s); p.setTimeInSeconds (secs); p.setBpm (bpm.load());
        p.setTimeSignature (TimeSignature { 4, 4 });
        const double ppq = secs * bpm.load() / 60.0;
        p.setPpqPosition (ppq); p.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        p.setIsPlaying (playing.load());
        return p;
    }
};

//==============================================================================
struct Instance
{
    int id = 0;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    Transport transport;
    std::thread audio, automation;
    bool noAutomation = false, notesOnly = false, fast = false;
    std::atomic<bool> running { false }, autoPaused { false }, midiPaused { false }, sendPanic { false };
    std::mutex procLock;   // held while processing; taken by the message thread for prepare/release
    Config cfg { 48000, 256, false };
    std::mt19937 rng;

    // statistics (audio thread writes, logger reads)
    std::atomic<int64_t> blocks { 0 }, overruns { 0 }, nanBlocks { 0 }, hotBlocks { 0 };
    std::atomic<double> loadSum { 0 }, loadMax { 0 }, peakMax { 0 };
    std::atomic<int> loadN { 0 };
    std::atomic<int64_t> cpuOverruns { 0 }, cpuShort { 0 }; std::atomic<double> cpuMax { 0 };
    int64_t notesSinceSound = 0, silentSamples = 0; int silentReports = 0;
    static double threadCpu()
    {
        timespec ts {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec + ts.tv_nsec * 1.0e-9;
    }
    // what the "host" was doing on the message thread while a block ran late
    enum Action { idle, getState, setState, program, editorOpen, editorClose, automationJump, numActions };
    std::atomic<int> action { idle };
    std::atomic<int64_t> spikesBy[numActions] {};
    std::atomic<double> worstBy[numActions] {};
    // last automation jump (index, time) so spikes can be tied to a parameter
    std::atomic<int> lastJump { -1 }; std::atomic<int64_t> lastJumpUs { 0 };
    std::mutex spikeMutex; std::map<juce::String, std::pair<int, double>> spikeParams;
    static int64_t nowUs() { return std::chrono::duration_cast<std::chrono::microseconds> (Clock::now().time_since_epoch()).count(); }
    // tail measurement
    std::atomic<bool> measureTail { false }; std::atomic<double> tailSq { 0 }; std::atomic<int64_t> tailN { 0 };

    std::unique_ptr<juce::DocumentWindow> window;
    std::unique_ptr<juce::AudioProcessorEditor> editor;

    static float rnd (std::mt19937& r) { return std::uniform_real_distribution<float> (0, 1) (r); }

    void startThreads (Log& log)
    {
        running = true;
        audio = std::thread ([this, &log] { audioLoop (log); });
        automation = std::thread ([this] { automationLoop(); });
    }
    void stopThreads()
    {
        running = false;
        if (audio.joinable()) audio.join();
        if (automation.joinable()) automation.join();
    }

    void prepare (const Config& c)
    {
        std::lock_guard<std::mutex> l (procLock);
        plugin->releaseResources();
        cfg = c;
        transport.sr = c.sr;
        plugin->setNonRealtime (c.offline);
        plugin->setRateAndBufferSizeDetails (c.sr, c.block);
        plugin->prepareToPlay (c.sr, c.block);
    }

    //--------------------------------------------------------------------------
    void audioLoop (Log& log)
    {
        juce::AudioBuffer<float> buf;
        juce::MidiBuffer midi;
        struct Held { int ch, note; int64_t off; };
        std::vector<Held> held;
        bool sustain = false;
        auto deadline = Clock::now();
        int64_t pos = 0;
        std::mt19937 r (rng());
       #if JUCE_MAC
        // DAWs run audio on high-priority threads (performance cores); do the same so timings are comparable
        pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0);
       #endif

        while (running)
        {
            Config c; { std::lock_guard<std::mutex> l (procLock); c = cfg; }
            // Cubase sends shorter blocks too (e.g. around loop points / automation splits)
            int n = c.block;
            if (! c.offline && rnd (r) < 0.15f) n = 1 + (int) (rnd (r) * (float) (c.block - 1));
            midi.clear();

            if (sendPanic.exchange (false))
            {
                // like pressing stop in a DAW: note-offs for everything still held, then pedal up / all notes off
                for (auto& h : held) midi.addEvent (juce::MidiMessage::noteOff (h.ch, h.note), 0);
                for (int ch = 1; ch <= 16; ++ch)
                {
                    midi.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 0), 0);
                    midi.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
                }
                held.clear(); sustain = false;
            }
            else if (! midiPaused)
            {
                // note offs due in this block
                for (auto it = held.begin(); it != held.end();)
                    if (it->off < pos + n) { midi.addEvent (juce::MidiMessage::noteOff (it->ch, it->note), (int) juce::jlimit<int64_t> (0, n - 1, it->off - pos)); it = held.erase (it); }
                    else ++it;
                const double blockSecs = n / c.sr;
                // new notes: on average ~4 per second, sometimes chords
                if (rnd (r) < 4.0 * blockSecs && held.size() < 24)
                {
                    const int ch = rnd (r) < 0.85f ? 1 : 1 + (int) (rnd (r) * 16);
                    const int chord = rnd (r) < 0.25f ? 3 + (int) (rnd (r) * 3) : 1;
                    const int root = 24 + (int) (rnd (r) * 72);
                    const int at = (int) (rnd (r) * (float) (n - 1));
                    const double len = rnd (r) < 0.1f ? 4.0 + rnd (r) * 8.0 : 0.03 + rnd (r) * 1.2;
                    for (int k = 0; k < chord; ++k)
                    {
                        const int note = juce::jlimit (0, 127, root + k * (3 + (int) (rnd (r) * 2)));
                        midi.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) (1 + rnd (r) * 126)), at);
                        held.push_back ({ ch, note, pos + at + (int64_t) (len * c.sr) });
                    }
                }
                if (! notesOnly && rnd (r) < 0.5 * blockSecs) { sustain = ! sustain; midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, sustain ? 127 : 0), 0); }
                if (! notesOnly && rnd (r) < 6.0 * blockSecs) midi.addEvent (juce::MidiMessage::pitchWheel (1, (int) (rnd (r) * 16383)), (int) (rnd (r) * (float) (n - 1)));
                if (! notesOnly && rnd (r) < 6.0 * blockSecs) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, (int) (rnd (r) * 127)), (int) (rnd (r) * (float) (n - 1)));
                if (! notesOnly && rnd (r) < 0.5 * blockSecs) midi.addEvent (juce::MidiMessage::channelPressureChange (1, (int) (rnd (r) * 127)), 0);
                if (rnd (r) < 0.02 * blockSecs) { for (auto& h : held) midi.addEvent (juce::MidiMessage::noteOff (h.ch, h.note), 0); held.clear(); midi.addEvent (juce::MidiMessage::allNotesOff (1), 0); }
            }

            const int chans = juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels());
            buf.setSize (chans, n, false, false, true);
            buf.clear();
            // sidechain input (if present) gets a quiet pulse so the ducker has something to do
            if (plugin->getTotalNumInputChannels() > 0)
                for (int ch = 0; ch < plugin->getTotalNumInputChannels(); ++ch)
                    for (int i = 0; i < n; ++i) buf.setSample (ch, i, ((pos + i) % 24000) < 2000 ? 0.5f * std::sin ((float) (pos + i) * 0.02f) : 0.0f);

            double secs = 0, cpuSecs = 0;
            {
                std::lock_guard<std::mutex> l (procLock);
                if (n > cfg.block) continue;   // config changed under us
                const auto t0 = Clock::now(); const double c0 = threadCpu();
                plugin->processBlock (buf, midi);
                secs = std::chrono::duration<double> (Clock::now() - t0).count();
                cpuSecs = threadCpu() - c0;
            }
            transport.samples = pos;
            pos += n;

            // checks
            bool bad = false; float peak = 0; double sq = 0;
            for (int ch = 0; ch < plugin->getTotalNumOutputChannels(); ++ch)       // single outputs included
                for (int i = 0; i < n; ++i)
                {
                    const float v = buf.getSample (ch, i);
                    if (! std::isfinite (v)) { bad = true; continue; }
                    peak = juce::jmax (peak, std::abs (v)); sq += (double) v * v;
                }
            if (bad && nanBlocks++ < 3) log.problem ("Instanz " + juce::String (id) + ": NaN/Inf im Ausgang (" + juce::String (c.sr) + " Hz, Block " + juce::String (n) + ")");
            if (peak > 4.0f && hotBlocks++ < 3) log.problem ("Instanz " + juce::String (id) + ": Pegelexplosion, Spitze " + juce::String (peak, 2));
            if (peak > peakMax.load()) peakMax = peak;
            // a plug-in that stays silent for minutes while notes keep coming is a finding of its own
            if (! midiPaused && ! c.offline)
            {
                for (const auto m : midi) if (m.getMessage().isNoteOn()) ++notesSinceSound;
                if (peak > 1.0e-4f) { notesSinceSound = 0; silentSamples = 0; }
                else if (notesSinceSound > 0 && (silentSamples += n) > (int64_t) (120.0 * c.sr))
                {
                    if (silentReports++ < 3) log.problem ("Instanz " + juce::String (id) + ": seit 2 Minuten stumm trotz " + juce::String (notesSinceSound) + " Noten");
                    silentSamples = 0;
                }
            }
            if (measureTail) { tailSq = tailSq.load() + sq; tailN += n; }

            // a host's deadline is one hardware buffer even when it splits a block (loop seam, automation point),
            // so a short block is judged against the full buffer time; pacing below still uses the real length
            const double budget = c.block / c.sr;
            const double load = secs / budget;
            loadSum = loadSum.load() + load; ++loadN; ++blocks;
            if (load > loadMax.load()) loadMax = load;
            // wall time includes being pre-empted by the OS; thread CPU time is what CELL itself used
            if (! c.offline && cpuSecs / budget > 1.0)
            {
                ++cpuOverruns; if (n < c.block) ++cpuShort;
                if (cpuSecs / budget > cpuMax.load()) cpuMax = cpuSecs / budget;
            }
            if (! c.offline && load > 1.0)
            {
                ++overruns;
                const int a = action.load();
                ++spikesBy[a];
                if (load > worstBy[a].load()) worstBy[a] = load;
                const int lj = lastJump.load();
                juce::String key = "-";
                if (lj >= 0 && nowUs() - lastJumpUs.load() < 60000) key = plugin->getParameters()[lj]->getName (40);
                std::lock_guard<std::mutex> sl (spikeMutex);
                auto& e = spikeParams[key]; ++e.first; e.second = juce::jmax (e.second, load);
            }

            if (! c.offline && ! fast)
            {
                deadline += std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (n / c.sr));
                const auto now = Clock::now();
                if (deadline > now) std::this_thread::sleep_until (deadline);
                else if (now - deadline > std::chrono::seconds (1)) deadline = now;
            }
            else deadline = Clock::now();
        }
    }

    //--------------------------------------------------------------------------
    void automationLoop()
    {
        std::mt19937 r (rng());
        juce::Array<juce::AudioProcessorParameter*> params;
        // only CELL's own sound parameters: not the MIDI-CC proxies, bypass or program switch the VST3 wrapper adds
        // (bypass would pass the test's sidechain signal straight through and look like a stuck note)
        // Also left alone: what only routes or silences (MIDI channels, key ranges, module and layer switches, levels,
        // master). Randomising those kept modules deaf to the test's notes most of the time; the module switches are
        // exercised separately below, a few seconds off at a time.
        juce::Array<juce::AudioProcessorParameter*> switches;
        for (auto* q : plugin->getParameters())
        {
            const auto n = q->getName (64);
            if (n.startsWith ("MIDI CC") || n == "Bypass" || n == "Program" || q == plugin->getBypassParameter()) continue;
            if (n.endsWith (" An")) { switches.add (q); continue; }
            if (n.contains ("Kanal") || n.contains ("Tastatur") || n.contains ("Pegel") || n.contains (juce::String::fromUTF8 ("Lautstärke"))
                || n.contains ("Master")) continue;
            params.add (q);
        }
        // every module on, so every engine hears the notes
        for (auto* q : switches) { q->beginChangeGesture(); q->setValueNotifyingHost (1.0f); q->endChangeGesture(); }
        juce::AudioProcessorParameter* switchedOff = nullptr; int64_t switchBackUs = 0;
        struct Ramp { juce::AudioProcessorParameter* p; float from, to; int steps, i; };
        std::vector<Ramp> ramps;
        while (running)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
            if (noAutomation || autoPaused || params.isEmpty()) continue;
            // smooth automation lanes (like drawn Cubase automation)
            if (ramps.size() < 3 && rnd (r) < 0.05f)
            {
                auto* p = params[(int) (rnd (r) * (float) params.size()) % params.size()];
                ramps.push_back ({ p, p->getValue(), rnd (r), 20 + (int) (rnd (r) * 400), 0 });
                p->beginChangeGesture();
            }
            for (auto it = ramps.begin(); it != ramps.end();)
            {
                const float t = (float) ++it->i / (float) it->steps;
                it->p->setValueNotifyingHost (it->from + (it->to - it->from) * t);
                if (it->i >= it->steps) { it->p->endChangeGesture(); it = ramps.erase (it); } else ++it;
            }
            // jumps (switches, choices, preset-like edits)
            if (rnd (r) < 0.08f)
            {
                const int idx = (int) (rnd (r) * (float) params.size()) % params.size();
                auto* p = params[idx];
                lastJump = p->getParameterIndex(); lastJumpUs = nowUs();
                p->beginChangeGesture(); p->setValueNotifyingHost (rnd (r)); p->endChangeGesture();
            }
            // a module switched off for 2-4 s now and then, then back on
            if (switchedOff == nullptr && ! switches.isEmpty() && rnd (r) < 0.0005f)
            {
                switchedOff = switches[(int) (rnd (r) * (float) switches.size()) % switches.size()];
                switchedOff->beginChangeGesture(); switchedOff->setValueNotifyingHost (0.0f); switchedOff->endChangeGesture();
                switchBackUs = nowUs() + 2000000 + (int64_t) (rnd (r) * 2000000.0f);
            }
            else if (switchedOff != nullptr && nowUs() > switchBackUs)
            {
                switchedOff->beginChangeGesture(); switchedOff->setValueNotifyingHost (1.0f); switchedOff->endChangeGesture();
                switchedOff = nullptr;
            }
            // transport
            if (rnd (r) < 0.002f) transport.bpm = 60.0 + rnd (r) * 140.0;
            if (rnd (r) < 0.001f) transport.playing = ! transport.playing.load();
        }
        for (auto& rp : ramps) rp.p->endChangeGesture();
        if (switchedOff != nullptr) switchedOff->setValueNotifyingHost (1.0f);
    }
};

//==============================================================================
struct Soak
{
    juce::AudioPluginFormatManager fm;
    juce::PluginDescription desc;
    std::vector<std::unique_ptr<Instance>> inst;
    Log log;
    juce::File outDir;
    std::mt19937 rng;
    bool fast = false;
    bool editors = true, noAutomation = false, notesOnly = false, noHostOps = false;
    int nextId = 1, configIndex = 0;
    int64_t editorsOpened = 0, stateChecks = 0, stateFails = 0, tailChecks = 0, tailFails = 0, programChanges = 0, churns = 0, configChanges = 0;
    std::map<juce::String, std::pair<int, double>> spikeParams;
    int64_t totalSpikes[Instance::numActions] {}; double worstSpike[Instance::numActions] {};
    double startRss = 0, warmRss = 0; std::vector<double> rssHistory;

    float rnd() { return std::uniform_real_distribution<float> (0, 1) (rng); }

    std::unique_ptr<Instance> create (const juce::MemoryBlock* state)
    {
        juce::String err;
        auto i = std::make_unique<Instance>();
        i->plugin = fm.createPluginInstance (desc, kConfigs[configIndex].sr, kConfigs[configIndex].block, err);
        if (i->plugin == nullptr) { log.problem ("Instanz konnte nicht erzeugt werden: " + err); return {}; }
        i->id = nextId++;
        i->rng.seed (rng());
        i->noAutomation = noAutomation; i->notesOnly = notesOnly; i->fast = fast;
        i->plugin->enableAllBuses();
        i->plugin->setPlayHead (&i->transport);
        if (state != nullptr) i->plugin->setStateInformation (state->getData(), (int) state->getSize());
        i->prepare (kConfigs[configIndex]);
        i->startThreads (log);
        return i;
    }

    void destroy (Instance& i)
    {
        for (int a = 0; a < Instance::numActions; ++a) { totalSpikes[a] += i.spikesBy[a].exchange (0); worstSpike[a] = juce::jmax (worstSpike[a], i.worstBy[a].exchange (0)); }
        closeEditor (i);
        i.stopThreads();
        i.plugin->releaseResources();
        i.plugin.reset();
    }

    void openEditor (Instance& i)
    {
        if (! editors || i.editor != nullptr) return;
        if (auto* e = i.plugin->createEditorIfNeeded())
        {
            i.editor.reset (e);
            i.window = std::make_unique<juce::DocumentWindow> ("CELL Dauertest " + juce::String (i.id), juce::Colours::black, 0);
           #if JUCE_MAC
            i.window->setUsingNativeTitleBar (true);
           #endif
            i.window->setContentNonOwned (e, true);
            i.window->setTopLeftPosition (40 + 30 * (i.id % 5), 40 + 30 * (i.id % 5));
            i.window->setVisible (true);
            ++editorsOpened;
        }
        else log.problem ("Editor ließ sich nicht erzeugen");
    }

    void closeEditor (Instance& i)
    {
        if (i.window) { i.window->clearContentComponent(); i.window.reset(); }
        i.editor.reset();
    }

    // compare what the user sees (value text): a host may send any normalised value to a
    // switch or choice, the plug-in snaps it to a legal step
    static juce::StringArray texts (juce::AudioPluginInstance& p)
    {
        juce::StringArray v; for (auto* q : p.getParameters()) v.add (q->getCurrentValueAsText()); return v;
    }

    void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void stateRoundTrip (Instance& i)
    {
        // a VST3 host hands parameter changes to the processor with the next audio block, so wait until a few blocks
        // have run after the last automation step; only then does the plug-in's state contain every change
        i.autoPaused = true; pump (60);
        for (const auto b0 = i.blocks.load(); i.blocks.load() < b0 + 4;) { pump (10); if (! i.running) break; }
        const auto beforeGet = texts (*i.plugin);
        juce::MemoryBlock mb;
        i.action = Instance::getState; i.plugin->getStateInformation (mb); i.action = Instance::idle;
        const auto before = texts (*i.plugin);
        if (before != beforeGet) log.line ("Hinweis: Parameter änderten sich während des Speicherns (Testablauf, kein Befund)");
        i.action = Instance::setState; i.plugin->setStateInformation (mb.getData(), (int) mb.getSize()); i.action = Instance::idle;
        pump (250);
        const auto after = texts (*i.plugin);
        ++stateChecks;
        juce::StringArray diffs;
        auto& ps = i.plugin->getParameters();
        for (int k = 0; k < before.size() && k < after.size(); ++k)
            if (before[k] != after[k]) diffs.add (ps[(int) k]->getName (40) + " " + before[k] + " -> " + after[k]);
        if (! diffs.isEmpty())
        {
            ++stateFails;
            if (stateFails <= 5)
            {
                log.problem ("Speichern/Laden verändert Parameter: " + diffs.joinIntoString (", ").substring (0, 400));
                outDir.getChildFile ("zustand-" + juce::String (stateFails) + ".state").replaceWithData (mb.getData(), mb.getSize());
            }
        }
        i.autoPaused = false;
    }

    void tailTest (Instance& i)
    {
        i.autoPaused = true; i.midiPaused = true; pump (30);
        // keep long delay feedback out of the way: this checks for stuck notes, not for echoes
        // (VST3 parameter IDs are numbers, so go by the name the plug-in shows)
        for (auto* q : i.plugin->getParameters())
            if (q->getName (64) == "Delay Feedback" && q->getValue() > 0.6f) q->setValueNotifyingHost (0.6f);
        i.sendPanic = true;
        pump (22000);
        // a long echo or reverb tail can still be audible after 22 s but keeps getting quieter; a stuck note does not
        auto measure = [&]
        {
            i.tailSq = 0; i.tailN = 0; i.measureTail = true;
            pump (1000);
            i.measureTail = false;
            const double rms = i.tailN > 0 ? std::sqrt (i.tailSq / (double) i.tailN) : 0.0;
            return 20.0 * std::log10 (rms + 1.0e-12);
        };
        double db = measure();
        ++tailChecks;
        bool stuck = db > -60.0;
        if (stuck && db < -40.0)
        {
            pump (4000);
            const double later = measure();
            stuck = later > -60.0 && db - later < 3.0;
            db = later;
        }
        if (stuck)
        {
            ++tailFails;
            juce::MemoryBlock mb; i.plugin->getStateInformation (mb);
            auto f = outDir.getChildFile ("haengt-" + juce::String (tailFails) + ".state");
            f.replaceWithData (mb.getData(), mb.getSize());
            log.problem ("Instanz " + juce::String (i.id) + ": Klang hört nach Note-Off nicht auf (" + juce::String (db, 1) + " dBFS nach über 22 s), State in " + f.getFileName());
        }
        i.midiPaused = false; i.autoPaused = false;
    }

    void applyConfig (int index)
    {
        configIndex = index;
        for (auto& i : inst) i->prepare (kConfigs[index]);
        ++configChanges;
        log.line ("Konfiguration: " + juce::String (kConfigs[index].sr, 0) + " Hz, Block " + juce::String (kConfigs[index].block) + (kConfigs[index].offline ? " (Offline-Export)" : ""));
    }

    void report (double minutes)
    {
        const double rss = rssMB();
        rssHistory.push_back (rss);
        juce::String s; s << juce::String (minutes, 1) << " min | RAM " << juce::String (rss, 0) << " MB";
        for (auto& i : inst)
        {
            const int n = i->loadN.exchange (0);
            const double avg = n > 0 ? i->loadSum.exchange (0) / n : 0;
            s << " | #" << i->id << " Last " << juce::String (avg * 100, 1) << "% max " << juce::String (i->loadMax.exchange (0) * 100, 0)
              << "% Aussetzer " << (int) i->overruns.load() << " (davon CPU " << (int) i->cpuOverruns.load() << ", in kurzen Bloecken " << (int) i->cpuShort.load() << ", max " << juce::String (i->cpuMax.exchange (0) * 100, 0) << "%) Spitze " << juce::String (i->peakMax.exchange (0), 2);
        }
        log.line (s);
    }

    int run (const juce::File& pluginFile, double minutes, int instances)
    {
        fm.addDefaultFormats();
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile (types, pluginFile.getFullPathName());
        if (types.isEmpty()) { log.problem ("Kein VST3-Plug-in gefunden in " + pluginFile.getFullPathName()); return 2; }
        desc = *types[0];
        log.line ("Plug-in: " + desc.name + " " + desc.version + " (" + desc.pluginFormatName + ")");

        startRss = rssMB();
        for (int k = 0; k < instances; ++k) if (auto i = create (nullptr)) inst.push_back (std::move (i));
        if (inst.empty()) return 2;

        const auto t0 = Clock::now();
        auto elapsedMin = [&] { return std::chrono::duration<double> (Clock::now() - t0).count() / 60.0; };
        double nextReport = 0.5, nextConfig = 4, nextState = 0.3, nextProgram = 1, nextTail = 2, nextEditor = 0.2, nextChurn = 9;

        while (elapsedMin() < minutes)
        {
          // a real host drains the Objective-C autorelease pool after every event; without this, everything the
          // plug-in window releases (views, layers, backing images) would pile up on macOS and look like a leak
          JUCE_AUTORELEASEPOOL
          {
            pump (100);
            const double m = elapsedMin();
            auto& pick = *inst[(size_t) (rnd() * (float) inst.size()) % inst.size()];

            if (m >= nextReport) { report (m); nextReport += 0.5; if (warmRss == 0 && m > 10) warmRss = rssMB(); }
            if (noHostOps) { nextState = nextProgram = nextTail = nextEditor = nextChurn = nextConfig = 1e9; }
            if (m >= nextState)  { stateRoundTrip (pick); nextState = m + 0.3 + rnd() * 0.7; }
            if (m >= nextProgram && pick.plugin->getNumPrograms() > 1)
            {
                pick.action = Instance::program;
                pick.plugin->setCurrentProgram ((int) (rnd() * (float) pick.plugin->getNumPrograms()) % pick.plugin->getNumPrograms());
                pick.action = Instance::idle;
                ++programChanges; nextProgram = m + 0.5 + rnd();
            }
            if (m >= nextTail)   { tailTest (pick); nextTail = m + 3 + rnd() * 3; }
            if (m >= nextEditor)
            {
                if (pick.editor) { pick.action = Instance::editorClose; closeEditor (pick); }
                else             { pick.action = Instance::editorOpen;  openEditor (pick); }
                pick.action = Instance::idle;
                nextEditor = m + 0.2 + rnd() * 0.8;
            }
            if (m >= nextConfig)
            {
                int k; do k = (int) (rnd() * (float) std::size (kConfigs)) % (int) std::size (kConfigs); while (k == configIndex);
                applyConfig (k);
                // an offline export phase lasts one minute, then back to realtime
                nextConfig = m + (kConfigs[k].offline ? 1.0 : 3 + rnd() * 5);
            }
            if (m >= nextChurn && inst.size() > 1)
            {
                // delete a track and add a new one that loads the state of another (like duplicating a track)
                const size_t victim = (size_t) (rnd() * (float) inst.size()) % inst.size();
                juce::MemoryBlock mb; inst[(victim + 1) % inst.size()]->plugin->getStateInformation (mb);
                destroy (*inst[victim]);
                inst[victim] = create (&mb);
                if (inst[victim] == nullptr) { inst.erase (inst.begin() + (long) victim); }
                ++churns; nextChurn = m + 8 + rnd() * 6;
            }
          }
        }

        report (elapsedMin());
        const char* actionNames[] = { "nichts", "State lesen", "State laden", "Preset-Wechsel", "Editor öffnen", "Editor schließen", "Automationssprung" };
        for (int a = 0; a < Instance::numActions; ++a)
        {
            int64_t n = 0; double w = 0;
            for (auto& i : inst) { n += i->spikesBy[a].load(); w = juce::jmax (w, i->worstBy[a].load()); }
            totalSpikes[a] += n; worstSpike[a] = juce::jmax (worstSpike[a], w);
        }
        juce::String sp = "Aussetzer nach Ursache:";
        for (int a = 0; a < Instance::numActions; ++a) if (totalSpikes[a] > 0) sp << " " << actionNames[a] << " " << (int) totalSpikes[a] << " (max " << juce::String (worstSpike[a] * 100, 0) << "%)";
        log.line (sp);
        for (auto& i : inst) for (auto& [k, v] : i->spikeParams) { auto& e = spikeParams[k]; e.first += v.first; e.second = juce::jmax (e.second, v.second); }
        {
            std::vector<std::pair<juce::String, std::pair<int, double>>> v (spikeParams.begin(), spikeParams.end());
            std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.second.first > b.second.first; });
            juce::String t = "Aussetzer kurz nach Automationssprung von:";
            for (size_t k = 0; k < v.size() && k < 25; ++k) t << " " << v[k].first << " " << v[k].second.first << " (max " << juce::String (v[k].second.second * 100, 0) << "%);";
            log.line (t);
        }
        for (auto& i : inst) destroy (*i);
        inst.clear();

        // summary
        int64_t nan = 0, hot = 0; // per-instance counters are logged as problems already
        const double endRss = rssHistory.empty() ? 0 : rssHistory.back();
        double lateMax = 0, earlyMin = 1e9;
        for (size_t k = 0; k < rssHistory.size(); ++k)
        {
            if (k >= rssHistory.size() / 4 && k < rssHistory.size() / 2) earlyMin = juce::jmin (earlyMin, rssHistory[k]);
            if (k >= (rssHistory.size() * 3) / 4) lateMax = juce::jmax (lateMax, rssHistory[k]);
        }
        log.line ("==== Zusammenfassung ====");
        log.line ("Dauer " + juce::String (elapsedMin(), 1) + " min, Instanzen-Wechsel " + juce::String (churns) + ", Konfigurationen " + juce::String (configChanges)
                  + ", Presets " + juce::String (programChanges) + ", Editor geöffnet " + juce::String (editorsOpened));
        log.line ("Speichern/Laden geprüft " + juce::String (stateChecks) + ", fehlerhaft " + juce::String (stateFails)
                  + "; Ausklang geprüft " + juce::String (tailChecks) + ", hängend " + juce::String (tailFails));
        log.line ("RAM Start " + juce::String (startRss, 0) + " MB, nach Aufwärmen " + juce::String (warmRss, 0) + " MB, Ende " + juce::String (endRss, 0)
                  + " MB (zweites Viertel min " + juce::String (earlyMin, 0) + ", letztes Viertel max " + juce::String (lateMax, 0) + ")");
        if (earlyMin < 1e8 && lateMax > earlyMin * 1.25 + 50) log.problem ("Speicher wächst über die Zeit (mögliches Leck)");
        juce::ignoreUnused (nan, hot);
        log.line ("Probleme: " + juce::String (log.problems.size()));
        for (auto& p : log.problems) log.line ("  " + p);
        return log.problems.isEmpty() ? 0 : 1;
    }
};

#if JUCE_LINUX
 #include <dlfcn.h>
static int ignoreXErrors (void*, void*) { return 0; }   // headless X servers without a window manager lack some atoms
#endif

// --inspect: what a host sees through the real VST3 interface, and whether wheel, bend and pedal arrive
static int inspect (const juce::String& file)
{
    juce::AudioPluginFormatManager fm; fm.addDefaultFormats(); juce::VST3PluginFormat vst3; juce::OwnedArray<juce::PluginDescription> types; juce::String err;
    vst3.findAllTypesForFile (types, file); if (types.isEmpty()) { std::cout << "kein Plug-in\n"; return 2; }
    auto p = fm.createPluginInstance (*types[0], 48000, 512, err); if (p == nullptr) { std::cout << err << "\n"; return 2; }
    int midi = 0; for (auto* q : p->getParameters()) midi += q->getName (64).startsWith ("MIDI CC") ? 1 : 0;
    std::cout << "Parameter " << p->getParameters().size() << ", davon MIDI " << midi << "\n";
    for (int b = 0; b < p->getBusCount (false); ++b) std::cout << "Ausgang " << b << ": " << p->getBus (false, b)->getName() << (p->getBus (false, b)->isEnabled() ? " (an)" : " (aus)") << "\n";
    for (int b = 0; b < p->getBusCount (true); ++b) std::cout << "Eingang " << b << ": " << p->getBus (true, b)->getName() << (p->getBus (true, b)->isEnabled() ? " (an)" : " (aus)") << "\n";
    p->prepareToPlay (48000, 512);
    auto zeroCrossings = [&] (std::vector<juce::MidiMessage> pre)
    {
        juce::AudioBuffer<float> b (juce::jmax (2, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 512); int n = 0; float last = 0;
        for (int i = 0; i < 160; ++i)
        {
            b.clear(); juce::MidiBuffer m; if (i == 0) for (auto& x : pre) m.addEvent (x, 0); if (i == 4) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0); if (i == 100) m.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            p->processBlock (b, m);
            if (i >= 20 && i < 90) for (int k = 0; k < 512; ++k) { const float v = b.getSample (0, k); if (last < 0 && v >= 0) ++n; last = v; }
        }
        return n * 48000.0 / (70 * 512);
    };
    for (auto* q : p->getParameters()) if (q->getName (64) == "Osc Mischung A/B" || q->getName (64) == "Analog-Drift" || q->getName (64) == juce::String::fromUTF8 ("Osc A Wellenform / Position")) q->setValue (0);
    const double a = zeroCrossings ({}), up = zeroCrossings ({ juce::MidiMessage::pitchWheel (1, 16383) }), back = zeroCrossings ({ juce::MidiMessage::pitchWheel (1, 8192) });
    std::cout << "C3 " << a << " Hz, Pitchbend hoch " << up << " Hz, Mitte " << back << " Hz\n";
    return std::abs (12 * std::log2 (up / a) - 2) < 0.2 && std::abs (back - a) < 2 && midi < 120 ? 0 : 1;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String (argv[2]) == "--inspect") return inspect (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[1])).getFullPathName());
   #if JUCE_LINUX
    if (auto* x = dlopen ("libX11.so.6", RTLD_NOW | RTLD_GLOBAL))
        if (auto* fn = reinterpret_cast<void* (*) (int (*) (void*, void*))> (dlsym (x, "XSetErrorHandler"))) fn (ignoreXErrors);
   #endif
    juce::StringArray args; for (int i = 1; i < argc; ++i) args.add (juce::String::fromUTF8 (argv[i]));
    if (args.isEmpty()) { std::printf ("Aufruf: CellSoak <CELL.vst3> [--minutes N] [--instances N] [--out DIR] [--no-editor] [--seed N]\n"); return 2; }
    auto opt = [&] (const char* name, const juce::String& def) { const int k = args.indexOf (name); return k >= 0 && k + 1 < args.size() ? args[k + 1] : def; };

    Soak s;
    s.outDir = juce::File::getCurrentWorkingDirectory().getChildFile (opt ("--out", "cell-soak"));
    s.outDir.createDirectory();
    s.log.f = std::fopen (s.outDir.getChildFile ("soak.log").getFullPathName().toRawUTF8(), "w");
    s.editors = ! args.contains ("--no-editor");
    s.noAutomation = args.contains ("--no-automation");
    s.notesOnly = args.contains ("--notes-only");
    s.fast = args.contains ("--fast");   // no real-time pacing (diagnostics)
    s.noHostOps = args.contains ("--no-host-ops");   // no state/preset/config/editor activity: pure playback
    s.rng.seed ((unsigned) opt ("--seed", "1234").getIntValue());
    const int code = s.run (juce::File (args[0]), opt ("--minutes", "180").getDoubleValue(), opt ("--instances", "4").getIntValue());
    if (s.log.f) std::fclose (s.log.f);
    return code;
}
