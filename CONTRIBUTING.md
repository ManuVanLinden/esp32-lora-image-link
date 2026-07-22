# Contributing to ESP32 LoRa Image Link

Thank you for helping improve ESP32 LoRa Image Link. Contributions can cover firmware,
protocol robustness, documentation, hardware validation, and reproducible field measurements.

## Before opening an issue

Use the issue templates and search existing issues first. Hardware reports are useful only when they
include the exact board, radio module, wiring, power source, antenna, region, build environment, and
serial log. Do not post Wi-Fi passwords, private images, precise deployment coordinates, or other
sensitive information.

For suspected vulnerabilities, follow [SECURITY.md](SECURITY.md) instead of opening a public issue.

## Development setup

The embedded firmware is built with PlatformIO. Native protocol tests use CMake and CTest.

```sh
pio run -e sender
pio run -e receiver
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Run formatting before submitting C++ changes:

```sh
clang-format -i path/to/changed_file.cpp path/to/changed_file.hpp
```

Do not commit local radio settings, generated firmware, build directories, received images, or secrets.

## Pull requests

Keep pull requests focused. A good pull request:

- explains the problem and the chosen approach;
- links the relevant issue when one exists;
- adds or updates native tests for protocol behavior;
- builds both `sender` and `receiver` PlatformIO environments;
- updates documentation when configuration, wiring, or behavior changes;
- preserves compatibility or documents a protocol-version change;
- does not weaken packet bounds, image-size limits, or parser validation; and
- separates measured radio results from estimates.

Protocol changes must describe behavior under packet loss, duplication, reordering, stale ACKs, and
counter wraparound. Changes to defaults must consider airtime and regional radio restrictions. Never
present a radio profile as universally legal.

## Hardware test reports

When practical, include:

- sender and receiver board revisions;
- SX127x model and module frequency range;
- complete pin mapping;
- supply voltage and regulator rating;
- antenna type;
- image dimensions and encoded byte count;
- frequency, bandwidth, spreading factor, coding rate, and transmit power;
- fragment count, retransmission count, elapsed time, RSSI, and SNR; and
- whether the test was line-of-sight and the approximate distance.

Do not claim a maximum range from a single test. Environment, antenna placement, interference, radio
settings, and local rules all materially affect results.

## Commit and review expectations

Use clear, imperative commit messages. By contributing, you agree that your contribution is licensed
under the Apache License 2.0. Maintainers may ask for changes to keep the firmware safe on constrained
devices and interoperable across supported configurations.
