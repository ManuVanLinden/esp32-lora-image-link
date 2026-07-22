# Architecture

ESP32 LoRa Image Link transfers occasional, highly compressed still images over a raw point-to-point
SX127x LoRa link. It is intentionally not a video system and does not use LoRaWAN.

## Data flow

```text
AI Thinker ESP32-CAM                         ESP32 receiver
┌──────────────────────────────┐             ┌──────────────────────────────┐
│ OV2640 native JPEG capture   │             │ SX127x packet reception      │
│ Adaptive size-budget loop    │             │ Bounded image reassembly     │
│ Image manifest + fragments   │   LoRa      │ Whole-image validation       │
│ 8-fragment selective repeat  │ ──────────► │ Atomic latest-image swap     │
│ Retransmit missing fragments │ ◄────────── │ Selective acknowledgements   │
└──────────────────────────────┘             │ Wi-Fi AP + web latest JPEG   │
                                             │ Serial operational reporting │
                                             └──────────────────────────────┘
```

The sender asks the OV2640 for an already-compressed JPEG. If it exceeds the configured byte budget,
the sender increases compression and, if necessary, reduces resolution before capturing again. It then
announces the image metadata and splits the JPEG into bounded radio fragments.

The receiver accepts fragments for the active image, records them in a receive bitmap, and reports which
members of each eight-fragment window arrived. A JPEG becomes visible to clients only after all expected
bytes have arrived and the complete-image checksum succeeds. The previous valid image remains available
while a new transfer is incomplete.

## Components

### Camera sender

The sender owns the camera framebuffer from capture until the radio no longer needs its contents. It must
return every framebuffer to the camera driver on success, timeout, and error paths. Its responsibilities are:

- initialize the AI Thinker camera and PSRAM;
- obtain a JPEG within the configured size and quality limits;
- assign a new transfer identity;
- fragment without exceeding the radio payload limit;
- run the eight-fragment selective-repeat state machine;
- bound retry count and total transfer time; and
- report the outcome over serial.

### Shared radio link

`firmware/common/RadioLink` isolates RadioLib and SX127x details from the image protocol. Sender and
receiver must use identical frequency, bandwidth, spreading factor, coding rate, sync word, preamble,
header mode, and CRC settings. See [configuration.md](configuration.md).

### Image protocol

The protocol defines transfer metadata, data fragments, acknowledgements, checksums, and transfer
identity. It is safe to parse from untrusted radio input: every length and index is checked before memory
access. See [protocol.md](protocol.md).

### Receiver and local delivery

The receiver reassembles one bounded image transfer at a time. Once validation succeeds, it writes a
temporary LittleFS file and atomically promotes it as `/latest.jpg`, preserving the previous valid file if
publication fails. Its local Wi-Fi access point exposes a status page, `/latest.jpg`, and `/status.json`.
Serial provides human-readable boot, transfer, radio, and publication diagnostics; JPEG export over
serial is out of scope. The bundled host downloader fetches the image over HTTP.

Web requests and serial output must not mutate the buffer currently being filled by the radio. The
implementation reassembles in RAM and serves only the completed LittleFS file.

## Reliability model

LoRa packet CRC catches many link errors, but it does not prove that a full image is complete. The
protocol therefore combines:

- per-packet structural validation;
- an eight-fragment delivery bitmap;
- bounded retransmission of only missing fragments;
- transfer identity checks to reject stale traffic; and
- a whole-image checksum before publication.

Delivery is best effort. Interference, duty-cycle limits, a reset, or a sustained fade can still prevent
an image from completing. The sender abandons a transfer after configured limits rather than transmitting
forever.

## Resource constraints

The maximum encoded image size is a hard memory and protocol limit, not only a compression preference.
All multiplication and addition involving fragment counts and lengths must be checked for overflow before
allocating or copying. The receiver should reject an announced image larger than its configured buffer.

Long high-spreading-factor packets can block for substantial periods. Firmware must keep the watchdog
healthy, yield appropriately, and derive timeouts from packet time-on-air rather than assuming a fast
link.

## Non-goals

- live video or high-frame-rate capture;
- LoRaWAN interoperability;
- guaranteed delivery or real-time deadlines;
- confidentiality or sender authentication in the initial protocol;
- cloud storage or public-Internet exposure of the receiver; and
- a universal radio configuration that is legal in every region.
