# Configuration

All firmware settings are compile-time macros collected in `include/LoRaConfig.hpp`. Keep deployment
changes out of Git by copying the example override:

```sh
cp include/local_config.example.hpp include/local_config.hpp
```

`include/local_config.hpp` is ignored by Git and loaded before defaults. Define only values that differ
from the repository defaults. PlatformIO defines `LORA_ROLE_SENDER` or `LORA_ROLE_RECEIVER`, so one local
file can contain role-specific pin branches for both builds.

```sh
pio run -e sender
pio run -e receiver
```

Never commit a real Wi-Fi password. Re-copy or recreate the local override after cloning on another
machine.

## Settings that must agree

At minimum, sender and receiver must agree on:

- SX127x family and a frequency supported by both physical modules;
- frequency, bandwidth, spreading factor, coding rate, sync word, and preamble;
- explicit-header and PHY CRC behavior supplied by the shared radio code;
- sender and receiver node IDs;
- protocol version and eight-fragment window behavior; and
- a chunk size the receiver accepts.

Both builds must also use the same `LORA_DUTY_CYCLE_PERMILLE` and
`LORA_ACK_TURNAROUND_MS`: the sender uses those values to bound how long the receiver may legally wait
before transmitting an acknowledgement. If the receiver is configured more conservatively, copy that
stricter pacing value to the sender build as well.

The receiver image limit must be at least as large as the sender's byte budget. A mismatch normally causes
a rejected `START`; a PHY mismatch usually looks like no packets at all.

## Radio defaults

These defaults make the project reproducible; they are not a claim of legality or suitability.

| Macro | Default | Meaning |
| --- | ---: | --- |
| `LORA_RADIO_SX1278` | `0` | `0` selects SX1276/RFM95 class; `1` selects SX1278/Ra-02 class |
| `LORA_FREQUENCY_MHZ` | `868.0F` | RF centre frequency in MHz |
| `LORA_BANDWIDTH_KHZ` | `125.0F` | LoRa signal bandwidth in kHz |
| `LORA_SPREADING_FACTOR` | `7U` | LoRa spreading factor |
| `LORA_CODING_RATE` | `5U` | Denominator: `5` means 4/5, through `8` meaning 4/8 |
| `LORA_SYNC_WORD` | `0x12U` | Raw-LoRa link discriminator; not a password |
| `LORA_TX_POWER_DBM` | `14` | Requested radio output power |
| `LORA_PREAMBLE_LENGTH` | `8U` | Preamble symbols |
| `LORA_DUTY_CYCLE_PERMILLE` | `10U` | Simple pacing budget; 10 is 1%, while 0 disables the limiter |

Choose the frequency, power, bandwidth, antenna, and pacing after checking the radio module and current
rules where the device operates. The duty-cycle limiter does not prove compliance. See
[airtime-and-regulations.md](airtime-and-regulations.md).

Increasing spreading factor can improve sensitivity but rapidly increases airtime. Any timeout change
must account for the actual time-on-air of the longest data and acknowledgement frames.

## Timing and retries

| Macro | Default | Meaning |
| --- | ---: | --- |
| `LORA_ACK_TIMEOUT_MS` | `6000U` | Minimum sender wait for a control or window acknowledgement |
| `LORA_ACK_TURNAROUND_MS` | `40U` | Receiver delay before returning an ACK |
| `LORA_INTER_PACKET_GAP_MS` | `20U` | Sender gap between frames |
| `IMAGE_MAX_CONTROL_RETRIES` | `5U` | Maximum attempts for control exchanges |
| `IMAGE_MAX_WINDOW_ROUNDS` | `5U` | Maximum selective-repeat rounds per window |
| `RECEIVER_SESSION_TIMEOUT_MS` | `86400000UL` | Inactivity after which incomplete receiver state is discarded (24 hours) |

These are bounds, not delivery promises. The sender raises the ACK timeout to cover the configured PHY's
longest acknowledgement and the receiver's worst-case duty-cycle off-time; it also raises the inter-packet
gap for slow symbol times. The macros remain user-configured minimums. The long receiver session timeout
allows paced transfers to survive, but also holds the in-progress buffer longer. Use
`RadioLink::timeOnAirUs`, the bundled airtime calculator, and hardware logs when tuning.

## Addressing and image limits

| Macro | Default | Meaning |
| --- | ---: | --- |
| `SENDER_NODE_ID` | `1U` | Sender's 16-bit application node ID |
| `RECEIVER_NODE_ID` | `2U` | Receiver's 16-bit application node ID |
| `IMAGE_MAX_BYTES` | `8192U` | Adaptive JPEG target and receiver allocation limit |
| `IMAGE_CHUNK_BYTES` | `200U` | JPEG bytes carried in each full `DATA` frame |
| `IMAGE_WINDOW_CHUNKS` | `8U` | Fixed by the version 1 eight-bit receipt bitmap |

Node IDs must differ. Version 1 accepts chunks from 32 through 200 bytes and images no larger than 15,360
bytes. Keeping the default 8 KiB budget is friendlier to receiver RAM and airtime. Raising it requires
rechecking memory, fragment count, transfer time, and regulatory pacing on both devices.

Do not change the window from eight without introducing a new, documented protocol version.

## Camera settings

| Macro | Default | Meaning |
| --- | ---: | --- |
| `CAMERA_CAPTURE_INTERVAL_MS` | `1800000UL` | Automatic interval, 30 minutes |
| `CAMERA_STARTUP_DELAY_MS` | `5000U` | Delay before the first capture |
| `CAMERA_JPEG_QUALITY` | `30U` | Initial ESP32 camera JPEG quality value |
| `CAMERA_SATURATION` | `-2` | OV2640 saturation, from `-2` through `2` |

The ESP32 camera quality scale is inverse: larger numeric values mean stronger compression and lower
visual quality. The sender may increase this value and reduce frame size while trying to meet
`IMAGE_MAX_BYTES`. The low default saturation reduces colour variation; it is not a promise that every
camera module emits a standards-defined grayscale JPEG. See [compression.md](compression.md).

The capture interval must accommodate transfer airtime, retries, and mandatory channel off-time. A new
scheduled capture should not overwrite a framebuffer still used by an active transfer.

## Receiver Wi-Fi

| Macro | Default | Meaning |
| --- | --- | --- |
| `RECEIVER_WIFI_ENABLED` | `1` | Enable the local access point and HTTP service |
| `RECEIVER_WIFI_SSID` | `"LoRaImage-RX"` | Access-point name |
| `RECEIVER_WIFI_PASSWORD` | `"loraimage"` | Development password; change it |

Use at least eight characters for WPA2 and choose a unique password. The receiver is a local viewer, not
an Internet-facing server. Disabling Wi-Fi leaves serial reporting available.

## Default pin macros

The sender and receiver defaults are listed in [wiring.md](wiring.md). Every signal can be overridden:

- `LORA_SPI_HOST`
- `LORA_SPI_SCK_PIN`, `LORA_SPI_MISO_PIN`, and `LORA_SPI_MOSI_PIN`
- `LORA_CS_PIN` and `LORA_RESET_PIN`
- `LORA_DIO0_PIN` and `LORA_DIO1_PIN`

Pin changes must respect ESP32 boot straps, camera pins, PSRAM, flash, UART flashing, and the chosen SPI
host. Do not copy an ESP32 Dev Module pin map onto an AI Thinker ESP32-CAM.

## Compile-time validation

`LoRaConfig.hpp` rejects invalid roles, equal node IDs, zero image budgets, unsupported spreading factors
or coding-rate denominators, a non-eight fragment window, zero retry limits, timeouts outside the
wrap-safe `millis()` range, and out-of-range camera quality. Protocol metadata adds stricter runtime
limits.

Compile-time success does not validate physical wiring, module RF matching, Wi-Fi password strength, RF
regulations, or whether a timeout is long enough for the selected modulation.
