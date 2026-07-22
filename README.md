# ESP32 LoRa Image Link

Transfer aggressively compressed still images from an ESP32-CAM over a raw
SX127x LoRa link, then view the latest validated JPEG from a receiver-hosted
Wi-Fi page.

This project is for **low-rate still images, not video**. It uses the OV2640's
native JPEG encoder, adapts compression to a byte budget, fragments the JPEG,
selectively retransmits missing fragments, and verifies the completed image
before publishing it.

> **Radio notice:** raw LoRa is not LoRaWAN. The firmware does not work through
> LoRaWAN gateways, does not encrypt images, and cannot decide whether your
> frequency, power, antenna, or airtime is legal. Review the rules for your
> location before transmitting.

## What is included

- AI Thinker ESP32-CAM transmitter firmware with adaptive JPEG capture.
- ESP32 + SX127x receiver firmware with a Wi-Fi access point and `/latest.jpg`.
- A compact versioned wire protocol with CRC-16 per frame and CRC-32 per image.
- Eight-fragment selective-repeat windows: only missing packets are resent.
- Configurable SX1276 (868/915 MHz) and SX1278 (433 MHz) support through
  [RadioLib](https://github.com/jgromes/RadioLib).
- Conservative duty-cycle pacing, retry limits, duplicate handling, and stale
  session cleanup.
- Native C++ protocol tests, two PlatformIO firmware targets, CI, and small
  dependency-free host tools.

## How it works

```mermaid
flowchart LR
    CAM["OV2640 camera"] --> JPEG["Adaptive native JPEG<br/>target: <= 8 KiB"]
    JPEG --> TX["START + DATA windows<br/>CRC-16 frames"]
    TX --> AIR["SX127x raw LoRa"]
    AIR --> RX["Bitmap ACKs<br/>selective retransmit"]
    RX --> CHECK["Reassemble + CRC-32"]
    CHECK --> STORE["LittleFS latest.jpg"]
    STORE --> WEB["Receiver Wi-Fi page"]
```

The default data fragment is 200 bytes. After up to eight DATA frames, the
sender transmits a POLL. The receiver replies with an eight-bit bitmap; zeros
identify fragments that must be resent. START, POLL, and FINISH exchanges are
idempotent, so lost acknowledgements do not duplicate the delivered image.

## Hardware

You need:

- 1 × AI Thinker ESP32-CAM with OV2640, including a USB-to-UART programmer.
- 1 × ESP32 development board for the receiver.
- 2 × matching LoRa modules and antennas:
  - SX1276/RFM95-class modules for 868 or 915 MHz, or
  - SX1278/Ra-02-class modules for 433 MHz.
- Clean power. LoRa modules use **3.3 V logic and power**, not 5 V. A separate
  low-noise 3.3 V regulator with local 100 nF and at least 10 uF decoupling is
  strongly recommended; join the grounds.

Never transmit without a correct-band antenna attached.

### Default transmitter wiring

The ESP32-CAM uses the microSD pins for LoRa, so microSD cannot be used at the
same time.

| SX127x | AI Thinker ESP32-CAM |
|---|---:|
| SCK | GPIO14 |
| MISO | GPIO12 |
| MOSI | GPIO13 |
| NSS / CS | GPIO15 |
| RESET | GPIO2 |
| DIO0 | GPIO4 |
| DIO1 | not connected |
| VCC | regulated 3.3 V |
| GND | GND |

GPIO2, 4, 12, and 15 have board-specific boot, LED, or SD-card implications.
In particular, a radio breakout that drives MISO high during reset can prevent
an ESP32 with 3.3 V flash from booting because GPIO12 is a strapping pin. GPIO4
also drives the camera's bright flash LED. Read [the wiring guide](docs/wiring.md)
before assembling the sender.

### Default receiver wiring

| SX127x | ESP32 Dev Module |
|---|---:|
| SCK | GPIO18 |
| MISO | GPIO19 |
| MOSI | GPIO23 |
| NSS / CS | GPIO5 |
| RESET | GPIO14 |
| DIO0 | GPIO26 |
| DIO1 | GPIO33 |
| VCC | regulated 3.3 V |
| GND | GND |

All pins can be overridden in the local configuration file.

## Quick start

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html),
then clone this repository and create your untracked local configuration:

```bash
cp include/local_config.example.hpp include/local_config.hpp
```

Open `include/local_config.hpp`. At minimum, select the radio chip and set a
legal frequency for your hardware and region. Both devices must use identical
frequency, bandwidth, spreading factor, coding rate, sync word, and protocol
addresses. Keep their duty-cycle and acknowledgement-turnaround settings in
sync as well.

Build both targets:

```bash
pio run -e receiver
pio run -e sender
```

Flash the receiver, then the ESP32-CAM. Supply explicit serial ports when both
boards are connected:

```bash
pio run -e receiver -t upload --upload-port /dev/ttyUSB0
pio run -e sender -t upload --upload-port /dev/ttyUSB1
```

For the AI Thinker board, connect GPIO0 to GND only while flashing. Remove that
jumper and reset the board to run the camera firmware. Monitor either board at
115200 baud:

```bash
pio device monitor -e receiver
pio device monitor -e sender
```

The sender captures once after startup and then at the configured interval.
Send `c` in its serial monitor to request an extra capture. After a successful
transfer:

1. Join the receiver access point (default SSID `LoRaImage-RX`, password
   `loraimage`).
2. Open [http://192.168.4.1/](http://192.168.4.1/).
3. Or download the JPEG with `python3 tools/download_latest.py`.

## Compression and link settings

The default 8 KiB budget is a ceiling, not a fixed result. Scene detail, sensor
noise, lighting, and JPEG quality all change the encoded size. The transmitter
starts at QVGA (320 × 240), increases the OV2640 JPEG quality number to compress
more aggressively, and can fall back to QQVGA (160 × 120). In the Espressif
camera API, the quality scale is counterintuitive: **larger numbers mean lower
visual quality and smaller files**.

JPEG is already compressed, so applying gzip or LZ4 usually saves very little.
Reducing resolution, noise, colour variation, or JPEG quality is much more
effective.

Useful configuration controls include:

| Setting | Default | Purpose |
|---|---:|---|
| Image byte budget | 8,192 B | Recapture if the JPEG is too large |
| DATA bytes | 200 B | Application payload per image fragment |
| Window | 8 fragments | Bitmap acknowledgement interval |
| Frequency | 868.0 MHz | Must match hardware and local rules |
| Bandwidth | 125 kHz | Must match on both nodes |
| Spreading factor | 7 | Increase only when the link budget requires it |
| Coding rate | 4/5 | Must match on both nodes |
| TX power | 14 dBm | Hardware and regional limits still apply |
| Duty cycle | 1% | Simple per-device transmit pacing |

See [configuration](docs/configuration.md) and
[compression](docs/compression.md) for the exact macros and trade-offs.

## Airtime is the limiting resource

For a 6,000-byte JPEG at SF7, BW125, CR 4/5, the bundled calculator estimates
about 11 seconds of aggregate RF airtime with no packet loss. A sender obeying
a simple 1% duty-cycle budget has a lower bound of roughly 18 minutes. Higher
spreading factors can turn the same transfer into hours.

Run the estimate for your settings:

```bash
python3 tools/airtime.py 6000 --sf 7 --bandwidth 125000 --duty-cycle 1
```

These are estimates, not benchmarks or legal advice. Retries, interference,
processing gaps, dwell-time limits, listen-before-talk rules, and receiver ACK
airtime can add delay. See [airtime and regulations](docs/airtime-and-regulations.md).

## Protocol and safety properties

The protocol is deliberately small and bounded:

- Frames are at most 218 bytes, below the SX127x 255-byte LoRa payload limit.
- Nodes and a random nonzero transfer ID identify each unicast session.
- Metadata bounds are checked before the receiver accepts bytes.
- A received bitmap makes duplicates harmless and supports out-of-order DATA.
- CRC-16 rejects malformed application frames; the radio PHY CRC is also on.
- CRC-32 validates the exact completed JPEG before it replaces `latest.jpg`.
- A completed-transfer cache makes a repeated FINISH acknowledgement safe.
- Timeouts and retry counts are finite; a bad image is never published.

The CRCs detect accidental corruption; they provide **no authentication or
confidentiality**. Anyone with compatible radio settings can receive or forge
traffic. Do not send sensitive images. Details are in
[the wire protocol](docs/protocol.md) and [security notes](docs/security.md).

## Repository layout

```text
firmware/sender/       ESP32-CAM capture and transfer state machine
firmware/receiver/     Reassembly, validation, storage, and web server
firmware/common/       SX127x radio and airtime helpers
lib/LoRaImageProtocol/ Portable protocol codec and assembler
include/               Defaults and local configuration example
tests/                 Native protocol and failure-injection tests
tools/                 Airtime estimator and JPEG downloader
docs/                  Hardware, protocol, configuration, and troubleshooting
.github/               CI and contribution templates
```

## Development

Run the portable tests without embedded hardware:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Then compile both firmware environments with `pio run`. Hardware-in-the-loop
checks and contribution expectations are documented in [CONTRIBUTING.md](CONTRIBUTING.md).

## License

Licensed under the [Apache License 2.0](LICENSE). Third-party libraries keep
their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
