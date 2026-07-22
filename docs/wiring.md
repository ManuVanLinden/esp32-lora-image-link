# Wiring reference

Disconnect power before wiring. Verify the exact pin labels and voltage requirements of the SX127x
breakout; vendors use `NSS`, `CS`, or `SS` for the same chip-select signal.

## Sender: AI Thinker ESP32-CAM

The sender uses the ESP32-CAM's microSD/HSPI pins. Do not initialize or insert a microSD card with this
wiring.

| SX127x signal | AI Thinker pin | Configuration macro | Notes |
| --- | ---: | --- | --- |
| SCK | GPIO14 | `LORA_SPI_SCK_PIN` | Shared with microSD clock |
| MISO | GPIO12 | `LORA_SPI_MISO_PIN` | Boot-strap hazard; radio must release MISO while CS is inactive |
| MOSI | GPIO13 | `LORA_SPI_MOSI_PIN` | Shared with microSD data |
| NSS / CS | GPIO15 | `LORA_CS_PIN` | Active low; also a boot-strap/microSD pin |
| RESET | GPIO2 | `LORA_RESET_PIN` | SX127x reset; also an ESP32 boot-strap/microSD pin |
| DIO0 | GPIO4 | `LORA_DIO0_PIN` | Also drives the onboard bright flash LED |
| DIO1 | Not connected | `LORA_DIO1_PIN = -1` | Version 1 sender does not require it |
| VCC | Regulated 3.3 V | — | Never connect a bare radio module to 5 V |
| GND | GND | — | Common ground is mandatory |

Default sender SPI host: `HSPI`.

GPIO12 selects ESP32 flash supply behavior during reset. Some radio boards or level converters pull MISO
high even when NSS is high, causing a boot loop or no serial output. Test MISO behavior or add appropriate
hardware isolation; do not defeat the strap casually. GPIO4 may flash brightly when DIO0 changes, which
is expected with the reference wiring.

## Receiver: ESP32 Dev Module

| SX127x signal | ESP32 pin | Configuration macro | Notes |
| --- | ---: | --- | --- |
| SCK | GPIO18 | `LORA_SPI_SCK_PIN` | Default VSPI clock |
| MISO | GPIO19 | `LORA_SPI_MISO_PIN` | Default VSPI MISO |
| MOSI | GPIO23 | `LORA_SPI_MOSI_PIN` | Default VSPI MOSI |
| NSS / CS | GPIO5 | `LORA_CS_PIN` | Active low |
| RESET | GPIO14 | `LORA_RESET_PIN` | SX127x reset |
| DIO0 | GPIO26 | `LORA_DIO0_PIN` | Radio receive/transmit interrupt |
| DIO1 | GPIO33 | `LORA_DIO1_PIN` | Radio interrupt used by receiver configuration |
| VCC | Regulated 3.3 V | — | Confirm breakout requirements |
| GND | GND | — | Common ground is mandatory |

Default receiver SPI host: `VSPI`.

“ESP32 Dev Module” covers many boards. Check that these GPIO numbers are actually broken out and free on
the selected model. Do not use labels such as `D5` without mapping them to ESP32 GPIO numbers.

## Recommended assembly order

1. Leave both boards unpowered and attach correct-band antennas to both radios.
2. Connect ground between each ESP32 and its own radio.
3. Connect the regulated 3.3 V radio supply and local decoupling.
4. Connect SCK, MISO, MOSI, and NSS.
5. Connect radio reset and DIO lines.
6. Check continuity, shorts, and VCC-to-ground resistance before applying power.
7. Power the receiver and confirm normal boot with serial logs.
8. Power the sender without its radio if necessary, then with the radio, to isolate boot-strap problems.
9. Test at short range with conservative TX power before any range experiment.

Never connect or disconnect an antenna while transmitting.

## Overriding pins

Copy the local configuration example and edit only the untracked copy:

```sh
cp include/local_config.example.hpp include/local_config.hpp
```

It contains separate `LORA_ROLE_SENDER` and `LORA_ROLE_RECEIVER` branches. Override all related pins in
the appropriate branch and rebuild that endpoint. Keep the reference table with the physical unit; pin
mismatches are one of the most common causes of radio initialization failure.

Before choosing alternate ESP32-CAM pins, account for:

- OV2640 camera data, clock, sync, and control signals;
- PSRAM and flash connections;
- GPIO0 bootloader/camera-clock behavior;
- GPIO1/GPIO3 serial flashing and logs;
- microSD signals and boot straps; and
- whether the chosen SPI host and pins are supported by the framework.

## First electrical checks

With a multimeter and then serial logs, verify:

- radio VCC is close to 3.3 V at idle and during transmission;
- all local grounds are continuous;
- NSS idles high and toggles during SPI transactions;
- SCK and MOSI show activity during radio initialization;
- the radio version read succeeds before camera capture begins; and
- DIO0 reaches the configured ESP32 pin.

If either endpoint fails to boot or detect its radio, stop transmitting and follow
[troubleshooting.md](troubleshooting.md).
