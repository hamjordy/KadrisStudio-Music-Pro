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

The device layer will prepare processing resources before audio starts and communicate parameter changes through bounded real-time-safe mechanisms.

## Current implementation boundary

The JUCE application initializes audio I/O, exposes the native JUCE device settings panel, and clears the output buffer. Configuration validation has automated unit tests. Playback graph, recording, monitoring, and mixing are not implemented yet.
