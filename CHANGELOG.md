# Changelog

The library follows [Semantic Versioning](https://semver.org). The **protocol** has its
own version, the `version` byte in every frame (`SYNCFLIP_VERSION`).

## [1.0.0]

First public release. Implements **SyncFlip protocol v3**:

- 26-byte event frame (LINE_START, TRICK, LINE_END) with exact `time_ms` on the tracker clock
- trick list with instant, sustained and spinning tricks; combo rules
- motion stats per trick: peak rotation, pop and landing g, air time, sensor-limit flags
- Clock-based time sync, Control (`CAM_START` / `CAM_STOP`) and Status for the LINKED / CAM modes
- Log framing for offline dumps (8-byte header + 32-byte records)
- host tests; builds as an ESP-IDF component or a plain CMake library
- licensed under GPLv3
