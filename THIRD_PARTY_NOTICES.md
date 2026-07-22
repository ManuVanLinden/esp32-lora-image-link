# Third-party notices

ESP32 LoRa Image Link is licensed under the Apache License 2.0. Its build may download or link against
third-party components under their own licenses, including:

- the Espressif Arduino core for ESP32 and its `esp32-camera` component;
- PlatformIO Core and the Espressif 32 platform packages;
- RadioLib; and
- the native test framework selected by the build.

Those projects are not relicensed by this repository. Their authoritative license texts and copyright
notices are distributed with the corresponding packages or source repositories. PlatformIO resolves the
exact versions used by a build from `platformio.ini`; review the resolved dependency graph before
redistributing firmware.

Source files copied or adapted from an upstream project must retain the upstream copyright and license
notice. Test images and documentation assets added to this repository must be original, generated for
the project, or accompanied by a license that permits redistribution.
