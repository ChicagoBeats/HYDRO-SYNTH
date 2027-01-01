HYRDO DIGITAL - VST3 source (not yet compiled or tested)
BUILD ON GITHUB: put the CONTENTS of this folder (including .github) in a new repository,
open Actions, wait for "Build VST3", download HyrdoDigital-x64 or -Win32.
BUILD ON A PC: Visual Studio 2022 + CMake + Git:
  cmake -S . -B build -A x64   (or -A Win32 for a 32-bit DAW)
  cmake --build build --config Release
INSTALL: copy "Hyrdo Digital.vst3" to C:\Program Files\Common Files\VST3
JUCE is GPL/commercial licensed: check juce.com before you distribute or sell.
