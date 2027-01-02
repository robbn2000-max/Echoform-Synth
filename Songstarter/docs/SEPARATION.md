# Schnittstelle für die Stem Separation

Songstarter ruft die Separation als eigenes Programm auf. So lässt sich das Modell austauschen, ohne das Plug-in neu zu bauen, und ein Absturz dort beendet nie Cubase.

**Ort:** `~/Library/Application Support/Songstarter/Separator/`. Dort liegt entweder ein ausführbares Programm `songstarter-separator` oder eine `separator.json`:

```json
{ "command": ["{home}/venv/bin/python", "{home}/separate.py"] }
```

`{home}` steht für den Ordner selbst.

Liegt etwas davon auf einer anderen Festplatte, prüft Songstarter vor dem Start alle absoluten Pfade aus `command` und nennt die Platte, wenn sie fehlt. Weitere nötige Pfade, zum Beispiel Modelle, stehen optional in `"requires": ["/Volumes/…/models"]`.

**Cubase unter Rosetta:** Läuft Cubase als Intel-Programm auf Apple Silicon, startet macOS auch Kindprozesse zuerst als Intel. Ein Python mit reinen arm64-Bibliotheken bricht dann sofort ab. Deshalb die Architektur fest vorgeben, das schadet auch ohne Rosetta nicht:

```json
{ "command": ["/usr/bin/arch", "-arm64", "{home}/venv/bin/python", "{home}/separate.py"] }
```

**Fehlersuche:** stdout und stderr werden gelesen. Songstarter zeigt die letzte Zeile an und speichert die ganze Ausgabe samt Aufruf und Rückgabewert in `letzter-fehler.txt` in diesem Ordner.

**Vorbereitete Stems:** Steht in `separator.json` ein `"library": "/Volumes/…/Stems"`, sucht Songstarter beim Laden eines Loops dort nach einem Ordner mit dem Namen des Loops (ohne Endung). Darin liegen die WAVs und eine `stems.json` wie unten, zusätzlich mit `"source"` (Pfad des Loops), `"bytes"` (Dateigröße des Loops) und `"checked"`. Nur bei `"checked": true` und mindestens zwei Stems werden sie geladen, sonst der Loop als Ganzes. Alle Stems bekommen den Pegel des Originals, das Original liegt stumm auf dem Platz dahinter. Höchstens 15 Stems.

**Aufruf:** `<command> --input <input.wav> --output <Ordner>`. `input.wav` ist 32-bit-Float in der Abtastrate der Datei.

**Ausgabe auf stdout**, eine Zeile pro Meldung, sofort geschrieben (flush): `progress 0.42 Schlagzeug zerlegen`

**Ergebnis:** WAV-Dateien im Ordner und `stems.json`. Alle Stems haben Länge, Startpunkt und Abtastrate der Eingabe. Zusammen sollen sie wieder die Eingabe ergeben; was übrig bleibt, kommt als eigener Stem `other`.

```json
{ "stems": [ { "file": "kick.wav", "name": "Kick", "role": "kick" }, { "file": "rest.wav", "name": "Rest", "role": "other" } ] }
```

**Einzelne Schläge (freiwillig):** Ein Stem mit Kick, Snare oder Hi-Hat kann zusätzlich `"shots": [ { "file": "hihat-shot-01.wav", "type": "closed", "level": -14.2 } ]` haben. Das sind Schläge, die ganz ausklingen, im Pegel des Stems und nicht normalisiert, Anschlag höchstens 2 ms nach Dateianfang. `type`: `open` oder `closed`, bei Kick und Snare `normal` oder `ghost`. Höchstens 16, sinnvoll sind 4 bis 8. „Neuer Rhythmus“ nimmt sie vor längeren Pausen, in denen ein aus dem Stem geschnittener Schlag abreißen würde.

Drums, die sich nicht trennen lassen, dürfen gemeinsam kommen ("Kick und Hi-Hat"). Nennt der Name mehr als eine der Gruppen Kick, Snare und Becken, behandelt das Plugin die Spur wie einen ganzen Drum-Loop, gleich welche Drum-Rolle dabeisteht.

**Rollen:** `kick snare hat percussion drums bass chords lead pad vocal guitar piano fx other`. Höchstens 16 Stems. Rückgabewert 0 bei Erfolg, sonst eine verständliche letzte Zeile. Leere Stems (unter -60 dBFS) bitte weglassen.
