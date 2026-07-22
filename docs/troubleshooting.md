# Troubleshooting

Start with both devices one or two metres apart, fitted with correct antennas, using a known-good power
supply. Flash an unmodified checkout, open both serial monitors, and change one variable at a time.

## Information to capture

Record this before opening an issue:

- exact ESP32 boards and SX127x module markings;
- complete wiring and supply arrangement;
- PlatformIO environment and Git revision;
- sender and receiver radio settings;
- camera dimensions, JPEG quality value, byte budget, and encoded byte count;
- full boot and transfer logs from both devices;
- RSSI, SNR, packet/retry counts, and elapsed transfer time; and
- antenna, approximate distance, line-of-sight conditions, and region.

Remove passwords, private images, precise deployment coordinates, and other sensitive data.

## Device does not boot after connecting the radio

- Disconnect the SX127x and confirm the ESP32-CAM still boots.
- Check for shorts and verify that the radio is powered from 3.3 V, not 5 V.
- AI Thinker GPIO12, GPIO2, GPIO4, and GPIO15 participate in boot strapping or have board functions. An
  external module driving one to the wrong level during reset can prevent boot.
- Ensure GPIO0 is no longer tied to ground after flashing.
- Avoid using the serial RX/TX pins for radio signals while flashing or collecting logs.
- Confirm the selected wiring profile matches the physical build.

## Brownout, reboot, or corrupt image during transmit

ESP32-CAM and SX127x current peaks can expose a marginal supply.

- Use a short, good-quality USB cable and a regulated supply with adequate transient capacity.
- Do not power the radio from an under-rated USB-to-serial adapter output.
- Add local decoupling close to the radio module and keep ground wiring short.
- Verify the ESP32-CAM input pin and radio receive the voltages their board designs require.
- Lower TX power temporarily. If resets stop, investigate power integrity before continuing.

Do not disable brownout protection as the first fix; that can turn a visible reset into silent corruption.

## Camera initialization fails

- Build the `sender` PlatformIO environment for the AI Thinker ESP32-CAM profile.
- Confirm PSRAM is detected and the configured pin map is for the actual camera board.
- Reseat the camera ribbon cable with power removed and inspect its contact orientation.
- Remove microSD hardware or code that conflicts with the LoRa SPI wiring.
- Power-cycle after flashing; some camera failures persist across a soft reset.
- If a larger frame mode fails, test the smallest documented resolution first.

## Radio initialization fails

- Confirm module family and frequency range; SX1276/77/78/79 boards are not all wired or matched alike.
- Check 3.3 V, common ground, SCK, MOSI, MISO, NSS/CS, reset, and DIO0 against
  [wiring.md](wiring.md).
- Verify NSS and reset are not swapped; module labels vary.
- Attach the correct antenna before any transmit test.
- Check the serial error from RadioLib rather than retrying indefinitely.
- Use a multimeter or logic analyzer to verify NSS and SPI activity if the version register cannot be read.

## Sender transmits but receiver sees nothing

Every PHY parameter must match: frequency, bandwidth, spreading factor, coding rate, sync word, preamble,
explicit/implicit header mode, and PHY CRC. Also check:

- both devices use compatible radio modules and antennas for the selected frequency;
- receiver DIO0 is connected to the configured GPIO;
- the receiver returns to receive mode after sending an ACK;
- devices are not so close at maximum power that the receiver is overloaded; and
- the chosen frequency is legal and not occupied by strong interference.

Do not diagnose range until a short-distance bench transfer works.

## Transfer starts but never completes

- Compare the announced image length and fragment count with the receiver's configured maximum.
- Inspect the receipt bitmap and identify whether the same fragment or ACK is repeatedly missing.
- Increase a timeout only after comparing it with packet time-on-air at the selected radio settings.
- Confirm the last eight-fragment window masks unused bits correctly.
- Check that stale ACKs from an earlier transfer are rejected.
- Ensure the sender holds the camera framebuffer until the final fragment no longer needs it.
- Reduce JPEG byte budget and test again. Fewer fragments reduce opportunities for loss.
- Check duty-cycle or channel-access pauses; a legally necessary delay may look like a stall.

Retries are bounded by design. Sustained interference should produce a failed transfer, not an endless
transmission loop.

## Whole-image checksum fails

- Confirm sender and receiver run the same protocol version and byte order.
- Validate final-fragment length and image offset calculations.
- Make sure duplicate fragments do not append data a second time.
- Ensure a new transfer cannot overwrite a buffer still being served or checked.
- Use native tests with a captured packet sequence before blaming RF; packet CRC alone does not catch a
  reassembly bug.

## JPEG is consistently too large

- Start with 160 × 120 or another thumbnail-sized mode.
- Remember that a larger ESP32 camera `jpeg_quality` number means stronger compression.
- Test a detailed and a dark/noisy scene, not only a blank wall.
- Confirm every rejected camera framebuffer is returned before recapturing.
- Lower the configured image budget deliberately and use [compression.md](compression.md) to tune the
  fallback sequence.

## Receiver AP or image page is unavailable

- Wait for the receiver serial log to report that its AP is ready.
- Join that AP explicitly; phones may leave a network that has no Internet access.
- Disable mobile-data auto-switching or VPN routing temporarily while testing.
- Confirm an image has completed successfully. The receiver does not publish partial or checksum-failed
  transfers.
- Request the receiver address and latest-image route shown by the running firmware; do not assume a
  cloud or LoRaWAN gateway URL.
- If the previous image remains visible, rule out browser caching and inspect the transfer identity in
  receiver status.

## Receiver reports a LittleFS mount failure

- The receiver initializes a completely erased filesystem partition on first boot, but it deliberately
  does not auto-format a non-empty partition after a mount error.
- Keep the serial log and flash contents if the last image matters; a forced format destroys recovery
  data.
- If no stored image is needed, erase the receiver flash with `pio run -e receiver -t erase`, upload the
  receiver again, and let it initialize the erased partition.
- A sender that receives `StorageUnavailable` should stop before transmitting the JPEG. Fix receiver
  storage first instead of increasing retry limits.

## Serial output is unreadable

- Use the monitor speed configured by the relevant PlatformIO environment.
- Select the correct serial port and close other programs using it.
- Reset the board after opening the monitor to capture boot diagnostics.
- Receiver serial output contains operational status, not JPEG bytes. Fetch `/latest.jpg` or use the
  bundled downloader to save an image.

## Range is disappointing

- Use antennas designed for the actual frequency and keep them clear of metal, the camera ribbon, and
  noisy power converters.
- Verify antenna connector type; mismatched SMA and RP-SMA parts can appear connected without a centre
  contact.
- Improve antenna height and line of sight before increasing spreading factor or power.
- Review RSSI and SNR across several transfers, not one sample.
- Reduce image size and traffic frequency.
- Stay within local power, antenna, bandwidth, channel-access, and airtime rules.

Never transmit without a suitable antenna, and stop if the system causes harmful interference.
