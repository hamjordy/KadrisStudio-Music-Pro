# KadrisStudio Music Pro — Cubase Pro parity roadmap

## Product goal
Build a professional, original digital audio workstation with feature coverage comparable to Cubase Pro. This means comparable workflow categories and depth, not copying Steinberg code, assets, UI artwork, branding, or proprietary implementation. Every item must be implemented, tested, documented, and verified in a Windows release before it is marked complete.

## Workstreams and acceptance criteria

### 1. Project, session and workflow
- New/open/save projects; versioned project format; templates; autosave; crash recovery; backup/restore; missing-media relink; project collect/archive; undo/redo across all edits.
- Sample rate, bit depth, tempo, time signature, bars/beats/timecode, markers, ruler modes, locator ranges, metronome and count-in.
- Acceptance: round-trip project tests, recovery tests, media relink tests and large-session stress tests.

### 2. Audio engine and recording
- Stable low-latency engine; ASIO and WASAPI device support; configurable buffer/sample rate; input/output routing; mono/stereo/multichannel; latency reporting and compensation.
- Audio recording, punch in/out, pre-roll/post-roll, loop recording, takes, comp lanes, monitoring, input gain, record arming, grouped recording.
- Acceptance: real-device recording/playback tests across supported Windows devices, long-duration stability and dropout measurements.

### 3. Arrangement and editing
- Unlimited practical track types: audio, MIDI, instrument, folder, group, FX, VCA, marker and tempo/signature tracks.
- Clip move/trim/split/duplicate, snapping, grid, slip editing, fades/crossfades, time-stretch, pitch-shift, range editing, ripple editing, comping, track versions, lanes, grouping and track visibility.
- Acceptance: non-destructive edit tests, undo/redo coverage and session-scale performance tests.

### 4. MIDI and composition
- MIDI capture/editing; piano roll; drum editor; score editor; controller lanes; quantize; groove templates; humanize; velocity/probability; MIDI transform; expression/articulation maps; MIDI routing and external MIDI devices.
- Acceptance: MIDI import/export round trips and timing/quantize correctness tests.

### 5. Instruments, plugins and routing
- VST3 hosting, scanning, sandbox/crash isolation strategy, plugin presets, sidechain, automation, latency compensation, plugin delay reporting and instrument tracks.
- Built-in instruments and sound library; sampler; drum machine; synth; multi-output instruments; external hardware routing.
- Acceptance: plugin compatibility test matrix, crash recovery and latency-compensation tests.

### 6. Mixer, processing and automation
- Full channel strips; inserts; sends; pre/post routing; groups; FX channels; buses; control room; cue mixes; VCA; surround/immersive routing foundations.
- EQ, dynamics, gate, compressor, limiter, saturation, reverb, delay, modulation, metering, loudness and spectrum analysis.
- Track, clip, plugin and bus automation with read/write/touch/latch/trim modes and automation editing tools.
- Acceptance: signal-flow tests, automation playback/write tests, null/latency tests and audio render comparisons.

### 7. Audio analysis and advanced editing
- Waveform/spectral editing; spectral repair; transient detection; hitpoints; audio warp; tempo detection; phase alignment; sample editor; batch processing.
- Acceptance: deterministic DSP tests and artifact/quality listening test protocol.

### 8. Score, notation and production tools
- Score notation, chord track, chord assistant, arranger track, tempo track, signature track, marker track, lyric/text support and print/export.
- Acceptance: notation import/export and musical-event correctness tests.

### 9. Export, delivery and interoperability
- Real-time/offline export; stems; selected range; multiple formats; sample-rate conversion; dithering; loudness targets; metadata; batch export.
- Import/export WAV, AIFF, FLAC, MP3 where legally and technically supported, MIDI, tempo maps and interchange formats where feasible.
- Acceptance: file integrity, metadata, loudness and render determinism tests.

### 10. UI, accessibility and professional workflow
- Customizable workspaces; scalable high-DPI UI; keyboard shortcuts; command search; toolbars; docking; multiple windows; themes; localization; accessibility.
- Original KadrisStudio visual identity; professional splash/startup; onboarding; help and searchable documentation.
- Acceptance: UI automation, keyboard-only workflow checks, DPI/resizing tests and usability review.

### 11. Reliability, performance and release engineering
- Unit, integration, DSP, UI automation, regression, fuzz and stress tests; crash reports with privacy-safe opt-in; diagnostics; installer/uninstaller; signed release pipeline; portable build option.
- CPU, memory, disk streaming, plugin and latency benchmarks against defined reference sessions.
- Acceptance: release checklist, clean Windows install test, upgrade test, backup/recovery test and documented known limitations.

## Delivery policy
- Do not label a feature complete because a placeholder or UI control exists.
- Separate CI-green from hardware-tested and release-verified.
- Implement one coherent vertical slice at a time: code + tests + UI + documentation + release validation.
- Maintain a feature matrix with statuses: planned, in progress, CI green, hardware tested, release verified.
- Prioritize audio recording/input routing and a robust project/session foundation before cosmetic work.
