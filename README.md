# KadrisStudio Music Pro

**KadrisStudio Music Pro** is an open-source digital audio workstation (DAW) project. The goal is to build a reliable, modular, professional music-production environment with an original interface, audio engine, MIDI workflow, mixer, effects, and export pipeline.

> The project is in its initial foundation stage. Features are only marked complete after implementation and testing.

## Current development status

- [x] Public GitHub repository created
- [x] Initial C++20 / CMake / JUCE application foundation (source added)
- [ ] Successful Windows CI build
- [ ] Audio-device selection and diagnostics
- [ ] Track and arrangement model
- [ ] Audio playback and recording
- [ ] Mixer and routing
- [ ] MIDI editor and instruments
- [ ] Effects and VST3 hosting
- [ ] Automation and mastering
- [ ] Export and project recovery

## Technology

- C++20
- JUCE (application framework and audio I/O)
- CMake
- GitHub Actions (Windows build verification)

## Build on Windows

Requirements: Windows 10/11, Visual Studio 2022 with the Desktop development with C++ workload, CMake 3.22+, and Git.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
```

CMake downloads the pinned JUCE dependency during configuration. An internet connection is required the first time.

## Project structure

```
.github/workflows/       CI build checks
docs/                    Architecture and development notes
src/app/                 Application entry point and UI
src/audio/               Audio engine modules (planned)
tests/                   Automated tests (planned)
CMakeLists.txt
README.md
```

## Design principles

1. Real functionality over placeholder controls.
2. Real-time audio safety: no memory allocation, blocking I/O, or locks in the audio callback.
3. Modular architecture with clear ownership and thread boundaries.
4. Original KadrisStudio branding and original/licensed assets only.
5. Every feature must include meaningful tests before being called complete.

## License

The project license will be selected and documented before distributing release binaries. Third-party dependencies retain their own licenses.
