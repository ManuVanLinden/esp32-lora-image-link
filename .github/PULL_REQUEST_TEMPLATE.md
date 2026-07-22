## What changed

<!-- Describe the problem and the solution. Link an issue when applicable. -->

## Validation

<!-- List commands and hardware tests actually run. Do not report estimates as measurements. -->

- [ ] `cmake -S . -B build && cmake --build build`
- [ ] `ctest --test-dir build --output-on-failure`
- [ ] `pio run -e sender`
- [ ] `pio run -e receiver`
- [ ] Hardware validation performed, or not applicable/explained below

## Compatibility and safety

- [ ] Protocol serialization is unchanged, or the version and protocol documentation were updated.
- [ ] Packet lengths, fragment indices, image sizes, and arithmetic remain bounded.
- [ ] Wiring or configuration changes are documented.
- [ ] Radio-setting changes discuss airtime and do not claim universal regulatory compliance.
- [ ] No credentials, private images, generated firmware, or local configuration are included.

## Hardware test details

<!-- If applicable: boards, radio, pins, supply, antenna, settings, image size, retries, time, RSSI/SNR. -->
