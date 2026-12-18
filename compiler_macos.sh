#!/bin/bash
# Compilation d'Octopus (VST3, binaire universel) sous macOS - NINE HANDS | DSP
# Il faut les outils Xcode (xcode-select --install) et CMake (brew install cmake).
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake introuvable : brew install cmake"; exit 1; }
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE="$PWD/JUCE" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build build --config Release --parallel
B=$(ls -d build/Octopus_artefacts/VST3/Octopus.vst3 build/Octopus_artefacts/Release/VST3/Octopus.vst3 2>/dev/null | head -1)
codesign --force --deep --sign - "$B"
mkdir -p ~/Library/Audio/Plug-Ins/VST3
rm -rf ~/Library/Audio/Plug-Ins/VST3/Octopus.vst3
cp -R "$B" ~/Library/Audio/Plug-Ins/VST3/
echo "Octopus.vst3 installé dans ~/Library/Audio/Plug-Ins/VST3"
