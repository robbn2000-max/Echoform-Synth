# CELL – Synthesizer · Sampler · Klang-Import

(früher „Echoform“; bestehende Cubase-Projekte laden das Plug-in weiter, eigene Presets werden aus `Dokumente/Echoform/Presets` übernommen)

Echoform ist ein VST3-Instrument (plus Standalone-App), entwickelt und optimiert für **Cubase**.
Es besteht aus drei Teilen, die unabhängig voneinander arbeiten:

| Bereich | Was er macht |
|---|---|
| **Synth** | Zwei Oszillatoren, je wahlweise *Analog-Morph* (Sinus → Dreieck → Säge → Rechteck → Puls) oder *Wavetable* (8 eingebaute, bandbegrenzte Tabellen, Position modulierbar, Warp-Modi Sync/Biegen/Spiegeln/Quantisieren, eigene Wavetables importierbar – 2048er-Frame-Dateien oder beliebige Klänge, die automatisch in Einzelzyklen zerlegt werden), Rauschen, Sub-Oszillator, FM (B moduliert A), Analog-Drift, Multimode-Filter (TP12/TP24/BP/HP/Notch) mit Drive, Lautstärke- und Modulations-Hüllkurve (Ziele: Tonhöhe, FM, Wellenform, Mischung, Filter), LFO mit Tempo-Sync, Poly/Mono/Legato mit Glide, Modrad- und Aftertouch-Ziel.  Unison für Oszillator A (bis 7 Stimmen mit Verstimmung und Stereo-Breite). |
| **Klang-Import** | Eine Audiodatei hineinziehen: Echoform erkennt Tonhöhe, Hüllkurve, Helligkeit und Geräuschanteil und sucht dann mit einer evolutionären Strategie (CMA-ES) tausende Synth-Patches durch, rendert jeden und vergleicht ihn spektral (Mel-Spektrogramm + Lautheitsverlauf) mit dem Original. Die vier besten, möglichst unterschiedlichen Ergebnisse erscheinen als Varianten mit Ähnlichkeitswert.  **Loops und Melodien** werden in Noten zerlegt: Echoform baut eine saubere Note des Instruments nach und speichert die erkannte Melodie auf Wunsch als MIDI-Datei (Tempo aus dem Dateinamen, z. B. „…_140_…“). Die Resynthese nutzt das Original in voller Bandbreite, und die Stereo-Breite des Originals wird gemessen und übernommen. |
| **Sampler** | Separater Sampler mit eigener Hüllkurve, eigenem MIDI-Kanal und Tastaturbereich. Modus *Klassisch* (Repitch, Start/Ende, Loop mit Crossfade, Rückwärts) oder *Granular* (Grain-Größe, Dichte, Position, Scan-Tempo = Timestretch unabhängig von der Tonhöhe, Streuung, Pitch-Zufall, Stereo-Breite). Verfremdung: Bitcrusher, Downsampling, Drive, Filter. Grundton wird beim Laden automatisch erkannt. |
| **Drum-Sampler** | Zweite Ansicht der Sampler-Seite: 64 Pads (vier Bänke) ab C1, jedes mit eigenem Sound, Taste, Pegel, Pan, Tonhöhe, Hüllkurve, Filter, Drive, Start/Ende, Rückwärts und Choke-Gruppe. Sounds per Drag & Drop aus der Library, dem Sample-Finder, dem Finder oder der MediaBay; „Kit würfeln“ stellt ein komplettes Kit nach Genre zusammen. Kits stecken im Projekt und lassen sich als eigener Sound speichern. |
| **Bass-Labor** | Eigene Bass-Engine mit den Modi *Sub*, *808* (Pitch-Drop, langer Ausklang) und *Reese* (vier verstimmte Sägezähne + Sub, Stereo-Breite, Bewegung). Filter, vier Verzerrungsarten, Glide-Noten (überlappende Noten gleiten wie bei einer 808, Modus „Immer“), Pitchbend bis ±24 Halbtöne. Kick-Layer (Synth-Kick oder eigenes Kick-Sample) mit Versatz und Ducking, damit Kick und 808 sauber zusammenspielen. 8 Bass-Presets. Das Bass-Regal enthält zusätzlich alle 808-, Bass- und Reese-Sounds der Library; sie spielen mit den Reglern des Bass-Labors. |
| **Sample-Finder** | Durchsucht gewählte Ordner oder den ganzen Computer nach WAV/AIFF/FLAC/OGG/MP3, ordnet Samples automatisch Kategorien zu (Kick, Snare & Clap, Hi-Hat, Percussion, Drum-Loop, Bass & 808, Melodisch, Pad, Vocals, FX), erkennt Loops, BPM und Tonart (aus dem Namen oder per Analyse), Favoriten, Volltextsuche, Vorhören, Laden in Sampler/Kick/Klang-Import und Drag & Drop direkt in Cubase. Der Index wird zwischengespeichert. |
| **Tonart-Sperre** | Nur Töne der gewählten Tonart sind spielbar (11 Skalen); fremde Töne werden stumm geschaltet oder auf den nächsten Skalenton gezogen. Die Bildschirm-Klaviatur zeigt spielbare Tasten farbig, gesperrte grau. |
| **Sidechain** | Ducking über den Sidechain-Eingang (in Cubase per Sidechain-Taste) oder per MIDI-Trigger-Kanal, wahlweise für alles, Synth, Sampler oder Bass-Labor. |
| **Effekte** | Rack mit 16 Modulen in Signalreihenfolge: Gate, Kompressor, Transienten, Verstärker (sechs Typen von warm bis High-Gain, sechs Boxen), EQ, Stereo-Breite (Klar/Diffus, monokompatibel), Chorus, Phaser, Flanger, Ringmodulator, Tremolo/Auto-Pan/Zerhacker, Lo-Fi, Delay (digital, Bandecho, dunkel, Telefon), Hall (Klassik, Raum, Halle, Platte, Feder, Schimmer), Limiter, Ausgang. „Effekte wirken auf“ legt fest, welche Module durch das Rack laufen. |

Dazu: eine Library mit über 1600 Sounds (geöffnet über den Zellen-Monitor neben dem Logo, umschaltbar zwischen anpassbaren Synth-Sounds und Sampler-Sounds), eigene Presets (`Dokumente/CELL/Presets/*.efpreset`, inklusive eigener oder per Klang-Import erzeugter Wavetable), **Mutieren** (Klang zufällig variieren, Stärke einstellbar), **Zufall**, **Zurück** (Undo), skalierbare Oberfläche (50–200 %), Bildschirmtastatur.

## Cubase-spezifisch

* VST3-Kategorie *Instrument | Synth | Sampler* → erscheint in Cubase unter Synth und Sampler.
* Alle rund 240 Parameter sind automatisierbar und in Gruppen sortiert (Synth Oszillatoren, Synth Filter, …, Sampler, Effekte) – so sind sie in der Automationsliste und bei der Quick-Control-Zuweisung schnell zu finden.
* **Preset-Browser:** Effektseite → „Alle Sounds in den Cubase-Browser legen“ schreibt die Library als `.vstpreset` in den Preset-Ordner des Systems. Danach öffnet ein Klick auf das Preset-Feld oben am Plug-in-Fenster den Cubase-Browser, gefiltert nach Kategorie, Unterkategorie, Stil und Charakter; in der MediaBay erscheinen die Sounds ebenso.
* Projekte und `.vstpreset`-Dateien speichern den kompletten Zustand **inklusive des geladenen Samples** (als FLAC eingebettet, bis 121 s), Projekte bleiben also portabel.
* **Sidechain:** Sidechain-Taste im Plug-in-Fenster drücken und die Kick-Spur als Quelle wählen; CELL hört dann von selbst darauf. „Release“ ist die Zeit, nach der der Klang wieder ganz da ist, beim Audio-Eingang wie bei MIDI-Triggern.
* **Einzelausgänge:** *Studio → VST-Instrumente*, Rechtsklick auf CELL, *Ausgänge aktivieren*: „CELL Synth“, „CELL Sampler“, „CELL Bass“ und „CELL Kick“ als eigene Mixerkanäle, trocken und gleich laut wie im Mix.
* **Automation** wird innerhalb eines Puffers in Schritten von 64 Samples interpoliert und klingt bei jeder Puffergröße gleich. Werte lassen sich eintippen, wie sie angezeigt werden: „2,5 kHz“, „350 ms“, „-6 dB“, „C#2“.
* **Export:** zwei Exporte desselben Projekts sind identisch; zufällige Startphasen beginnen mit jedem Wiedergabestart von vorn.
* Eine Instanz, die nichts spielt, schläft und kostet praktisch keine Rechenzeit.
* Getrennte MIDI-Kanäle für Synth und Sampler: zwei MIDI-Spuren auf dieselbe Instanz routen.
* LFO und Delay folgen dem Projekttempo. Notennamen nach Cubase-Konvention (C3 = MIDI 60).
* Drag & Drop von Audiodateien aus Explorer/Finder oder der MediaBay.
* Sample-genaues MIDI-Timing, keine Latenz, Tail-Länge für den Hall gemeldet.

## Native Instruments Komplete Kontrol

Ein offizielles NKS-Siegel setzt einen Partnervertrag mit Native Instruments und deren NKS-SDK voraus und ist hier nicht enthalten. Echoform ist aber so aufgebaut, dass Komplete Kontrol es gut steuern kann: Die ersten 40 Parameter bilden die Gruppe „Schnellzugriff“ in fünf Achter-Seiten (Klang/Filter, Hüllkurven, Bass-Labor, Sampler, Effekte & Sidechain). Komplete Kontrol legt diese Reihenfolge automatisch auf die Regler; eigene Zuordnungen lassen sich dort als Preset speichern.

## Bauen

Benötigt: CMake ≥ 3.22 und einen C++17-Compiler. JUCE 8 wird automatisch geladen.

**Windows** (Visual Studio 2022 mit „Desktopentwicklung mit C++“):

```
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

Dann `build\Echoform_artefacts\Release\VST3\CELL.vst3` nach `C:\Program Files\Common Files\VST3\` kopieren.

**macOS** (Xcode-Kommandozeilenwerkzeuge):

```
cmake -B build -G Xcode
cmake --build build --config Release
```

Dann `CELL.vst3` nach `~/Library/Audio/Plug-Ins/VST3/` kopieren. Da das Plug-in nicht signiert ist, ggf. einmal `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/CELL.vst3` ausführen.

In Cubase danach *Studio → VST-PlugIn-Manager → Neu laden*.

### Installation auf dem Mac

Auf der Build-Seite unter *Artifacts* **Echoform-macOS** laden. Darin liegen `Echoform-VST3-macOS.zip` und `Echoform-App-macOS.zip`.

1. Beide ZIPs per Doppelklick entpacken.
2. `CELL.vst3` nach `~/Library/Audio/Plug-Ins/VST3/` kopieren (im Finder: Gehe zu → Gehe zum Ordner …). `CELL.app` in den Programme-Ordner ziehen.
3. Echoform ist nicht bei Apple notarisiert. macOS blockiert es deshalb beim ersten Start. Einmal im Terminal ausführen:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/CELL.vst3 /Applications/CELL.app
   ```
4. In Cubase: Studio → VST-Plug-in-Manager → Neu laden.

### Selbst bauen auf dem Mac (ein Befehl)

Falls der automatische Mac-Build nicht verfügbar ist: Quellcode-ZIP entpacken, Terminal öffnen und

```
bash ~/Downloads/Echoform-Quellcode/scripts/build-mac.sh
```

ausführen (Pfad anpassen). Das Skript prüft die Xcode-Kommandozeilenwerkzeuge und CMake, baut Echoform als Universal-Version (Apple Silicon und Intel) und installiert VST3 und App direkt an die richtigen Stellen.

### Standalone-App

Die App läuft ohne Cubase. Angeschlossene MIDI-Keyboards werden automatisch eingeschaltet. Audio-Ausgang, Puffergröße und MIDI-Geräte stellst du oben links unter **Options → Audio/MIDI Settings** ein. Ohne Keyboard spielst du über die Klaviatur unten. Die Einstellungen und der letzte Klang bleiben beim Beenden erhalten.

**Automatisch über GitHub:** Wird das Projekt in ein GitHub-Repository gelegt, baut `.github/workflows/build.yml` bei jedem Push Windows-, macOS- (Universal) und Linux-Versionen und stellt sie unter *Actions → Artifacts* zum Download bereit.

## Tests

`EchoformTests` (wird mitgebaut) prüft alle Presets, Stimmen-Modi, Filtertypen, Sampler-Modi, Tonhöhenerkennung, den Klang-Import (nachbauen eines bekannten Synth-Klangs und einer gezupften Saite) sowie das Speichern/Laden des Zustands. Mit `ECHOFORM_PACKTEST=<Ordner>` wird ein ganzer Sample-Ordner nachgebaut und vermessen (`ECHOFORM_PACKOUT` für Hörvergleiche, `ECHOFORM_PRESETOUT` speichert jeden Nachbau als Preset plus MIDI der Loops). Mit `ECHOFORM_BENCH=1` laufen zusätzlich alle Qualitätsstufen des Klang-Imports.

## Projektstruktur

```
Source/Params.*          Parameterdefinitionen (IDs, Gruppen, Bereiche)
Source/SynthEngine.*     Synth-Stimmen und Stimmenverwaltung
Source/SamplerEngine.*   Sampler (klassisch + granular)
Source/DrumKit.*         Drum-Sampler (64 Pads)
Source/Effects.*         Chorus, Delay, Hall, Master
Source/SoundMatcher.*    Analyse und Patch-Suche (CMA-ES)
Source/Presets.*         Werkspresets
Source/PluginProcessor.* Plug-in, Zustand, Preset-/Sample-Verwaltung
Source/PluginEditor.*    Oberfläche (Seiten); Source/Ui/ enthält Drum-Seite, Effekt-Rack, Bass-Regal, Vorhör-Tasten und Animationen
Source/FxModules.*       Module des Effekt-Racks (Verstärker, Boxen, Räume, Modulation, Dynamik)
Source/UiComponents.*    Look & Feel, Regler, Wellenform-/Hüllkurvenanzeigen
Tests/EngineTests.cpp    Kopflose Tests
```

Lizenzhinweis: Echoform nutzt JUCE (AGPLv3 bzw. kommerzielle JUCE-Lizenz) und das VST3-SDK von Steinberg. Für eine private Nutzung genügt die AGPL; für einen Verkauf ist eine JUCE-Lizenz nötig.

## Schriften
Die Oberfläche nutzt Chakra Petch, Share Tech Mono und im Sample-Browser Barlow Semi Condensed (alle SIL Open Font License, siehe `Resources/Fonts/`).

## Röhren-Darstellung
Die ganze Oberfläche wird wie auf einem gewölbten Röhrenbildschirm gezeigt (Krümmung, Scanlines, Vignette). Mausklicks werden durch dieselbe Verzerrung zurückgerechnet und treffen exakt. Der Schalter „Röhre“ oben rechts schaltet den Effekt aus; die Einstellung wird mit dem Projekt gespeichert. Das Bild lebt: Rauschen, wandernder Brummbalken, Flackern und gelegentliche Bildstörungen. Rechtsklick auf „Röhre“ stellt die Bewegung auf voll, dezent oder aus.

## Vorhören
Library, Bass-Regal, Drum-Sampler, Klang-Import und Sample-Finder haben dieselben drei Bedienelemente: Abspielen/Pause, Stopp und Lautstärke (der Strich markiert den Originalpegel). Dateien laufen dabei an den Effekten vorbei. Jede gespielte Taste beendet das Vorhören.

## Saiten und Metal
Oszillator-Typ „Saite“ ist ein gezupftes Saitenmodell: *Form* = Anschlagstelle, *Warp-Menge* = Dämpfung (Palm Mute), *Rauschen* = Plektrum, *Unison 2* = zweimal gespielt, links und rechts. Zusammen mit dem Verstärker im Rack entstehen daraus die Gitarren und Bässe im Genre „Metal“ (`tools/library/recipes.py`, Abschnitt METAL; `make_library.py … --only Metal` erzeugt nur diese neu, `refinish.py` wendet die Abschlussregeln auf vorhandene Sounds an).
