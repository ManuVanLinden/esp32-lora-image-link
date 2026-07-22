# Airtime and radio regulations

An image that feels tiny on Wi-Fi is large on LoRa. Airtime, not the nominal bit rate alone, determines
transfer latency, battery use, channel occupancy, and often regulatory compliance.

This guide is an engineering aid, not legal advice or a radio certification. The person operating the
device is responsible for selecting legal hardware, frequency, bandwidth, power, antenna, access method,
and transmission schedule for the place where it is used.

## Estimate before transmitting

Use the bundled estimator with the actual encoded JPEG size and planned radio settings:

```sh
python3 tools/airtime.py 6000 \
  --chunk 200 \
  --window 8 \
  --bandwidth 125000 \
  --sf 7 \
  --coding-rate 5 \
  --preamble 8 \
  --duty-cycle 1
```

The coding-rate argument is the denominator: `5` means 4/5 and `8` means 4/8. The duty-cycle argument
is a percentage and supplies only a simple lower bound; it does not decide whether the setup is legal.

With the estimator's current protocol assumptions, a 6,000-byte JPEG split into 30 fragments has about
11 seconds of ideal combined RF airtime at SF7, 125 kHz, and 4/5. The same input is over four minutes at
SF12. At a hypothetical one-percent sender duty cycle, the SF12 sender airtime alone corresponds to a
minimum interval of roughly 6.8 hours. These are no-loss calculations, not delivery guarantees.

## What the estimate includes

The tool calculates time-on-air for transfer-start control traffic, data fragments, window polls and
acknowledgements, and transfer completion traffic. It assumes explicit headers and PHY CRC. It does not
include:

- retransmissions caused by packet or ACK loss;
- channel assessment or listen-before-talk;
- mandatory off-time, dwell-time, hopping, or channel-use rules;
- processing, camera capture, Wi-Fi service, or RX/TX turnaround delay;
- oscillator error or interference; or
- packet changes made after the tool and protocol diverge.

Treat its result as a best-case planning number and measure completed transfers on the target firmware.

## LoRa airtime relationship

For spreading factor `SF` and bandwidth `BW`, symbol duration is:

```text
Tsymbol = 2^SF / BW
```

Packet time is the symbol duration multiplied by the preamble and encoded payload symbol counts. Payload
symbols also depend on byte length, coding rate, explicit/implicit header mode, PHY CRC, and low-data-rate
optimization. Raising spreading factor has a dramatic cost because symbol duration doubles at every step.

Practical tuning usually follows this order:

1. make the JPEG and packet count smaller;
2. use the lowest spreading factor that is reliable at the deployment site;
3. use an appropriate legal bandwidth and coding rate;
4. retransmit only missing fragments; and
5. increase the interval between captures.

Higher transmit power is not a substitute for a suitable antenna, good power integrity, or legal
operation.

## Duty cycle and off-time

If a rule genuinely permits a duty-cycle fraction `D`, a simple average lower bound after sender airtime
`Ttx` is:

```text
minimum interval = Ttx / D
off-time          = Ttx × (1 / D - 1)
```

For example, `D = 0.01` represents one percent. Do not apply this formula blindly: some jurisdictions or
sub-bands use dwell-time, frequency hopping, channel-access, listen-before-talk, adaptive power, or other
conditions instead of or in addition to a duty-cycle limit. Receiver ACK airtime is transmission too and
must be accounted for separately by the receiver.

## Select a region deliberately

There is no worldwide LoRa frequency. A module marketed as “433”, “868”, or “915” MHz does not grant
permission to use every frequency or power it can synthesize. Antenna matching and module certification
also matter.

Before editing `include/LoRaConfig.hpp` or a local override:

1. identify the country where each transmitter will operate;
2. consult the current rules from its national spectrum authority;
3. select a permitted band and application category;
4. check effective radiated power, bandwidth, duty cycle or access protocol, dwell time, and channel
   restrictions;
5. include antenna gain and cable loss when a rule limits radiated power; and
6. set a capture interval that remains compliant when retries and ACKs occur.

European CEPT recommendations are not automatically identical to national law. CEPT's current
[ERC/REC 70-03](https://docdb.cept.org/document/845) includes national implementation and restriction
information, while [ETSI's short-range-device overview](https://www.etsi.org/technologies/short-range-devices)
explains that operation is subject to each member state's frequency-management rules.

In the United States, review the current [47 CFR Part 15 general conditions](https://www.ecfr.gov/current/title-47/part-15/section-15.5),
the rule section applicable to the chosen operating mode, and the FCC's
[equipment authorization guidance](https://www.fcc.gov/general/equipment-authorization-procedures).
Part 15 operation generally must not cause harmful interference and must accept interference; a bare
development module does not automatically make an assembled product compliant.

For other regions, use the national regulator's current publications. LoRaWAN regional-parameter tables
can help identify common ecosystem bands, but they are not a substitute for regulations and do not turn
this raw-LoRa protocol into LoRaWAN.

## Operational checklist

- Attach the correct, matched antenna before enabling transmission.
- Confirm sender and receiver settings match exactly.
- Start at conservative power and a short bench distance.
- Log JPEG bytes, packet counts, retries, sender airtime, receiver airtime, and capture interval.
- Include failed attempts and control packets in channel-use calculations.
- Stop operation if it causes harmful interference.
- Re-check the rules when moving the equipment across a border or changing antenna, frequency, power, or
  radio firmware.
