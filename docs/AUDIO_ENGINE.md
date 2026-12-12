# Audio engine foundation

## Device configuration model

`kadris::audio::AudioDeviceConfig` is the first device-independent configuration model. It captures the requested backend, sample rate, buffer size, and channel counts, and validates values before they reach the device layer.

Initial supported sample rates: 44.1, 48, 88.2, 96, 176.4 and 192 kHz.

Initial supported buffer sizes: 32, 64, 128, 256, 512, 1024, 2048 and 4096 samples.

Backends represented by the model: automatic selection, ASIO, WASAPI and DirectSound. The desktop application now embeds JUCE's `AudioDeviceSelectorComponent`, backed by the `AudioAppComponent` device manager. This provides real device-type/device selection and the settings exposed by the active JUCE platform backend, including sample-rate, buffer-size, and channel controls where supported. Availability is platform- and driver-dependent; the configuration enum itself does not force a backend to exist.

## Real-time callback contract

The audio callback must remain bounded and predictable:
- no heap allocation or deallocation;
- no disk or network access;
- no blocking mutexes;
- no UI calls;
- no unbounded container operations.
- meter handoff atomics must be compile-time lock-free on supported targets; the build fails rather than silently permitting a potentially blocking float atomic implementation.

The device layer will prepare processing resources before audio starts and communicate parameter changes through bounded real-time-safe mechanisms.

## Current implementation boundary

The JUCE application initializes audio I/O, exposes the native JUCE device settings panel, and supports single-file audition. The multitrack mixer and block renderer are implemented as a tested processing core; actual clip loading into the callback is still in progress.


## First playback milestone (0.2.0)

The desktop application now supports selecting a local audio file and controlling
playback with Play, Pause, and Stop. JUCE's format manager registers its basic
formats (WAV, AIFF, FLAC, and Ogg Vorbis where the bundled JUCE build supports
them). The selected file is streamed through `AudioFormatReaderSource` and
`AudioTransportSource`; the device callback pulls the next block from the
transport instead of outputting silence.

File selection and reader creation happen on the message thread, not in the
audio callback. The reader source is retained for the transport lifetime and is
detached before being destroyed. This is a first single-file audition path,
not yet a multitrack arrangement, recording system, waveform editor, or mixer.


## Multitrack render core (milestone 0.4)

`kadris::audio::MultitrackMixer` is a JUCE-independent, allocation-free block renderer. It accepts non-owning views of prepared mono or stereo clip sample buffers and track controls, then sums clips that overlap the requested sample-accurate timeline block.

Implemented behavior:
- Sample-accurate clip start, source offset, and clip length.
- Multiple clips and tracks summed into stereo output.
- Mono sources are duplicated to left and right; stereo sources retain their channels.
- Track gain, mute, and solo handling (a muted solo track does not silence other tracks).
- Non-finite input samples are ignored and final output is limited to [-1, 1].
- Output buffers are cleared before rendering; no allocation, locks, or file access occur in the renderer.

The renderer only processes sample buffers supplied by its caller. It does not yet load project media, schedule disk streaming, apply fades/pan/automation, or connect the multitrack timeline to the JUCE device callback. Callers must prepare and keep all referenced sample memory alive for the duration of rendering. Unit tests cover offsets, block alignment, summing, mute/solo, mono/stereo handling, and output limiting.


## JUCE callback integration (milestone 0.5)

The application callback now invokes MultitrackBlockRenderer after the existing single-file transport. The renderer maintains a sample cursor across audio blocks, renders into preallocated fixed-size scratch buffers, and adds the result to the device output. Oversized callbacks are processed in bounded chunks. Stop resets the multitrack cursor.

The callback path uses fixed arrays and spans and does not allocate or access files. The render-plan array currently has zero active tracks, so this integration does not yet produce audible multitrack clips. Track sample buffers and immutable render-plan publication still need to be implemented before users can add and play clips. The existing single-file audition path remains separate.

The new block-renderer tests verify cursor continuity, reset, unequal output-channel lengths, silence for an empty plan, and overflow saturation. CI verifies compilation and unit tests; it does not verify physical audio-device behavior or real-time performance under load.


## Owned multitrack render plans (milestone 0.6)

`MultitrackRenderPlan` now owns the mono/stereo sample arrays for every clip
and builds the non-owning `TrackAudioView`/`ClipAudioView` structures used by
the real-time mixer. Construction and validation happen off the audio thread.
The plan rejects missing sample data, mismatched stereo channel lengths, and
non-finite track or clip gains. Once constructed, its sample and view storage
is immutable and its copy/move operations are disabled so internal view
pointers cannot be invalidated by moving the plan.

Important lifetime rule: owning the samples solves pointer lifetime inside the
plan, but not safe publication or destruction while a device callback is
reading it. The application must keep the plan alive until audio processing is
stopped or otherwise safely quiesced. Atomic shared ownership is intentionally
not used in the callback because releasing the final reference could destroy
large sample buffers on the real-time thread.

Automated tests now exercise owned mono/stereo buffers through the block
renderer, gain application, timeline alignment, and invalid-plan rejection.
This milestone prepares real clip playback but does not yet expose track/clip
editing in the application UI or publish a live plan to the device callback.


## Clip fade envelopes (milestone 0.7)

The multitrack mixer now supports sample-accurate linear fade-in and fade-out
envelopes per clip. Fade lengths are expressed in samples, are evaluated inside
the render loop without allocation or locks, and combine with track and clip
gain. A clip can therefore enter and leave the arrangement smoothly rather
than starting and stopping abruptly. Tests verify the envelope at the first,
middle, and final samples.

Owned render-plan validation also rejects zero-length clips, source ranges that
exceed their owned sample arrays, and track/clip gains outside the supported
0-to-4 range. This is defensive validation, not a substitute for UI-side
editing constraints.


## First playable multitrack import (milestone 0.8)

The desktop application can now import a supported audio file as a new
arrangement track. Decoding and plan construction happen on the message thread;
mono and stereo sample data are copied into owned clip buffers. The Play,
Pause, and Stop controls operate on the multitrack renderer, and imported tracks
are summed by the existing callback renderer.

Safety boundaries in this first implementation:
- The decoded project media is capped at 256 MiB.
- The imported file sample rate must match the active audio-device rate; files
  at other rates are rejected rather than played at the wrong speed.
- The device callback is shut down before replacing the immutable render plan,
  then audio I/O is restarted. This avoids freeing buffers while the callback
  can still read them, but causes a short audio interruption on each import.
- Files are currently fully decoded into RAM; streaming long recordings from
  disk, resampling, visible track lanes, clip editing, and project persistence
  remain future work.

CI verifies compilation and unit tests. Hardware playback still requires a
manual test on a Windows machine with an audio device.


## Audio input recording foundation (milestone 0.10)

The application now captures enabled device inputs through a bounded, preallocated
SPSC FIFO and writes WAV files on background worker threads. The audio callback
does not allocate, lock, or perform file I/O. Both the single multi-channel
recording path and per-track recording path use this separation.

Per-track recording supports record-arm state, a unique enabled hardware input
assignment for each armed track, one mono WAV take per armed track, and
automatic attachment of completed takes to their source tracks. Input channels
are compacted before assignments are resolved, so disabled hardware channels do
not shift the user's selected compact input indices. Invalid or duplicate
assignments reject recording before capture begins.

The recording FIFO indices are now required to be compile-time lock-free on
supported targets. A full FIFO rejects the incoming block rather than blocking
the audio callback or partially writing it; dropped-frame counters expose this
condition. The worker drains queued frames and closes the WAV file after the
audio callback has been detached.

Automated tests cover input compaction, assignment validation, armed-track bus
construction, FIFO behavior, WAV writing, and worker lifecycle. Hardware input
capture, long-duration stability, driver compatibility, and real-time load still
require manual testing with physical audio interfaces.
