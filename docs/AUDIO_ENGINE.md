# Audio engine foundation

## Device configuration model

`kadris::audio::AudioDeviceConfig` is the first device-independent configuration model. It captures the requested backend, sample rate, buffer size, and channel counts, and validates values before they reach the device layer.

Initial supported sample rates: 44.1, 48, 88.2, 96, 176.4 and 192 kHz.

Initial supported buffer sizes: 32, 64, 128, 256, 512, 1024, 2048 and 4096 samples.

Backends represented by the model: automatic selection, ASIO, WASAPI and DirectSound. Actual backend discovery, device selection, and hardware negotiation are the next implementation milestone; the enum does not claim those drivers are already connected.

## Real-time callback contract

The audio callback must remain bounded and predictable:
- no heap allocation or deallocation;
- no disk or network access;
- no blocking mutexes;
- no UI calls;
- no unbounded container operations.

The device layer will prepare processing resources before audio starts and communicate parameter changes through bounded real-time-safe mechanisms.

## Current implementation boundary

The current JUCE application initializes audio I/O and clears the output buffer. This milestone adds validated configuration data and automated unit tests; it does not yet provide a device-settings panel, playback graph, recording, or mixing.
