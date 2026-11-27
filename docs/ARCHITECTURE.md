# Architecture notes

## Initial application layer

The first milestone is a native JUCE desktop application built with C++20 and CMake. The UI and audio I/O are deliberately kept small while the core architecture is established.

## Planned module boundaries

- **Application**: lifecycle, windows, commands, preferences.
- **Audio**: device configuration, callback boundary, transport, graph, routing.
- **Project**: session model, media references, save/load, recovery.
- **Timeline**: tracks, clips, regions, editing operations.
- **MIDI**: events, piano roll, controllers, sequencing.
- **Mixer**: channels, buses, sends, inserts, metering.
- **Plugins**: VST3 discovery, validation, hosting and state.
- **UI**: reusable panels, themes, accessibility and workspaces.

## Real-time rules

The audio callback must not perform disk/network I/O, allocate or free memory, acquire blocking locks, or execute unbounded work. UI-to-audio communication will use bounded, thread-safe message passing and immutable snapshots where appropriate.

## Milestone 0.1

- Native application entry point.
- JUCE audio device initialization.
- Safe silent output callback.
- Initial dark KadrisStudio shell.
- Windows CI configuration.

The callback currently clears its output buffer. This is a safe foundation, not a claim that playback, recording, mixing, or effects are implemented.
