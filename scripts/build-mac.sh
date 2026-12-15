#!/bin/bash
# Baut CELL auf dem Mac und installiert VST3 + App.
# Benötigt: Xcode-Kommandozeilenwerkzeuge und CMake.
set -e
cd "$(dirname "$0")/.."

if ! xcode-select -p >/dev/null 2>&1; then
  echo "Xcode-Kommandozeilenwerkzeuge fehlen. Es öffnet sich ein Installationsfenster."
  echo "Nach der Installation dieses Skript einfach noch einmal starten."
  xcode-select --install || true
  exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  if command -v brew >/dev/null 2>&1; then
    brew install cmake
  else
    echo "CMake fehlt. Installiere es von https://cmake.org/download/ (macOS Universal .dmg),"
    echo "starte die CMake-App einmal und wähle 'Tools > How to Install For Command Line Use'."
    exit 1
  fi
fi

echo "== Konfigurieren (lädt beim ersten Mal JUCE herunter) =="
cmake -B build-mac -DCMAKE_BUILD_TYPE=Release
echo "== Bauen (dauert einige Minuten) =="
cmake --build build-mac --config Release --target Echoform_VST3 Echoform_Standalone -j "$(sysctl -n hw.ncpu)"

VST3_SRC="build-mac/Echoform_artefacts/Release/VST3/CELL.vst3"
APP_SRC="build-mac/Echoform_artefacts/Release/Standalone/CELL.app"
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Applications"
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/Echoform.vst3" "$HOME/Applications/Echoform.app"   # Vorgänger unter altem Namen
rm -rf "$HOME/Library/Audio/Plug-Ins/VST3/CELL.vst3" "$HOME/Applications/CELL.app"
cp -R "$VST3_SRC" "$HOME/Library/Audio/Plug-Ins/VST3/"
cp -R "$APP_SRC" "$HOME/Applications/"
codesign --force --deep -s - "$HOME/Library/Audio/Plug-Ins/VST3/CELL.vst3" >/dev/null 2>&1 || true
codesign --force --deep -s - "$HOME/Applications/CELL.app" >/dev/null 2>&1 || true
xattr -dr com.apple.quarantine "$HOME/Library/Audio/Plug-Ins/VST3/CELL.vst3" "$HOME/Applications/CELL.app" 2>/dev/null || true

echo
echo "Fertig."
echo "  VST3: ~/Library/Audio/Plug-Ins/VST3/CELL.vst3  (Cubase: Studio > VST-Plug-in-Manager > Neu laden)"
echo "  App:  ~/Applications/CELL.app"
