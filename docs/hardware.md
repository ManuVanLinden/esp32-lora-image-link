# Hardware guide

The reference build uses two separate ESP32 devices: an AI Thinker ESP32-CAM captures and sends JPEGs,
and an ESP32 Dev Module receives them. Each endpoint has its own SX127x radio and correct-band antenna.

## Bill of materials

| Quantity | Item | Notes |
| ---: | --- | --- |
| 1 | AI Thinker ESP32-CAM with OV2640 | Sender; PSRAM required for the intended camera workflow |
| 1 | ESP32 Dev Module | Receiver; use a board with enough free GPIO and memory |
| 2 | Matching SX127x modules | SX1276/RFM95 class for suitable 868/915 MHz builds, or SX1278/Ra-02 class for suitable 433 MHz builds |
| 2 | Correct-band antennas | Match module, frequency, impedance, connector, and local radiated-power rules |
| 1 | 3.3 V logic USB-to-UART adapter | Needed when the ESP32-CAM has no onboard USB interface |
| 2 | Stable power sources | Size for ESP32, camera, Wi-Fi, and radio current transients |
| 2 | Local 100 nF capacitors | Place close to each radio supply pin |
| 2 | Local bulk capacitors, at least 10 µF as a starting point | Final value depends on regulator, module, and wiring |
| — | Short wires or a PCB | Keep SPI, power, and ground paths short |

Breakout-board regulators and pin labels vary. Read the schematic or vendor documentation for the exact
module in hand rather than relying only on marketplace photos.

## Choosing a radio

`SX127x` names describe the transceiver family, not the complete RF design. A module includes matching
components intended for a frequency range. Choose two compatible modules and antennas for a frequency
permitted where they will operate.

The default firmware selects SX1276-class hardware at 868 MHz. That is only a build default. It may be
wrong for the physical module or illegal at the deployment location. Set `LORA_RADIO_SX1278`, frequency,
power, and all other PHY values deliberately in the untracked local configuration.

This project uses raw LoRa. LoRaWAN gateways cannot replace the second SX127x/ESP32 endpoint.

## Power design

SX127x radio pins are 3.3 V logic. Do not connect radio VCC or GPIO to 5 V unless the exact breakout
explicitly contains suitable regulation and level shifting.

Camera start-up, Wi-Fi beacons, and LoRa transmit bursts can coincide. Symptoms of a weak supply include
brownout messages, camera failures, radio resets, corrupt frames, or reboots when transmit power rises.

- Feed the ESP32-CAM through the input recommended by its board documentation, commonly its 5 V input.
- Prefer a dedicated, low-noise 3.3 V regulator for the SX127x rather than assuming the camera board's
  3.3 V output has spare transient capacity.
- Join sender ESP32 and sender radio grounds. Do the same at the receiver.
- Put 100 nF ceramic decoupling and local bulk capacitance close to each radio.
- Keep power and ground wires short and adequately sized.
- Measure the rail at the module during transmit if failures correlate with TX power.

Never “solve” brownouts first by disabling brownout detection. Repair the supply integrity.

## Antennas and RF safety

Attach a suitable antenna before any transmission. An absent or badly mismatched antenna can reduce range
and may stress the radio output stage. Verify connector families carefully: SMA and RP-SMA parts may screw
together while leaving the centre conductor unconnected.

Keep antennas away from metal enclosures, ground wires, the camera ribbon, digital cabling, and switch-mode
power converters. Maintain physical separation between the two bench antennas; testing at centimetre
range and maximum power can overload a receiver.

The antenna's gain contributes to effective radiated power. See
[airtime-and-regulations.md](airtime-and-regulations.md) before transmitting.

## AI Thinker ESP32-CAM constraints

The camera and PSRAM already occupy most GPIOs. The reference LoRa wiring reuses microSD signals, so the
microSD slot cannot be used simultaneously. Several remaining pins have boot-strap or board functions:

- GPIO12 is a flash-voltage strapping pin. A radio module that drives MISO high during reset can prevent
  a 3.3 V-flash board from booting.
- GPIO2 and GPIO15 also participate in ESP32 boot strapping.
- GPIO4 is connected to the bright onboard flash LED as well as the reference DIO0 signal.
- GPIO0 is a camera clock pin during normal operation and is pulled low only to enter the serial
  bootloader for flashing.
- GPIO1 and GPIO3 are used for serial programming and logs.

Use a radio breakout whose MISO is high-impedance while chip select is inactive. If the default build does
not boot, disconnect the radio and diagnose strap levels before changing software. Alternate wiring may
require a buffer, board modification, or custom PCB; validate it against the AI Thinker schematic.

## Flashing the sender

With power removed, connect the USB-to-UART adapter using 3.3 V logic levels, common ground, adapter TX to
ESP32-CAM RX, and adapter RX to ESP32-CAM TX. Pull GPIO0 to ground, power or reset the board, and upload the
`sender` environment. Then remove the GPIO0-to-ground jumper and reset to run.

Do not rely on an under-rated adapter to power the camera and radio during operation. Disconnect power
before moving the camera ribbon or radio wiring.

## Receiver storage and Wi-Fi

The receiver keeps an in-progress image separate from the latest published image and serves the latter
over a local Wi-Fi access point. The default 8 KiB image budget is chosen partly to keep this practical on
a normal ESP32. Increasing it can require more heap or a different buffering/storage strategy.

The default AP credentials are public development values. Change them before use outside a controlled
bench environment and follow [security.md](security.md).
