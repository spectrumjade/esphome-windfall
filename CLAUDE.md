# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Windfall is an ESPHome external component (`components/windfall/`) that receives Fine Offset weather sensors (Ecowitt, Ambient Weather, …; FSK on 868/915 MHz) through ESPHome's own `sx126x` (Heltec V3/V4) or `sx127x` (LilyGO T3) radio component and publishes them as ESPHome entities. The README is the user-facing reference for configuration and behavior (binding, rain, discovery, tuning).

## Commands

```sh
# Host unit tests (plain C++20, no ESPHome needed)
cmake -S tests -B build/tests && cmake --build build/tests && ctest --test-dir build/tests --output-on-failure

# One test (executables: test_decoder, test_mapping, test_binding, test_collision, test_rain)
cmake --build build/tests --target test_rain && ./build/tests/test_rain
ctest --test-dir build/tests -R test_rain --output-on-failure

# Compile an example against this checkout (rewrites the github:// source to a local path, adds dummy secrets)
python3 scripts/localize_example.py examples/heltec-v4.yaml build/esphome
esphome config build/esphome/heltec-v4.yaml
esphome compile build/esphome/heltec-v4.yaml

# Vendored decoder must stay byte-identical to upstream (CI checks this)
cd components/windfall && shasum -a 256 -c ../../tests/vendored.sha256
```

Tests use a tiny `CHECK()` macro from `tests/check.h` (no framework); a new test file must be added to the `foreach` list in `tests/CMakeLists.txt`, and a new plain-C++ source to the `windfall_core` library there.

CI compiles every example with the pinned minimum ESPHome (2026.11.0, `min_version`) and the latest release, plus a non-blocking pre-release job. Examples must contain `source: github://spectrumjade/esphome-windfall` or `localize_example.py` fails.

## Architecture

- **Two layers.** `windfall.*`, `windfall_station.*`, `windfall_button.h` depend on ESPHome. Everything `wf_*`, `proto_*` and `FineOffsetDecoder.*` is plain C++ with no ESPHome includes so it builds and is unit-tested on the host — keep it that way (shared helpers live in `wf_core.cpp`).
- **Flat directory is required**: ESPHome only copies top-level sources of an external component, so no subdirectories.
- **Data flow**: radio component → `Windfall` (hub, implements the radio's listener) `handle_packet()` → each enabled `Protocol::decode()` in turn (first success wins) → protocol-neutral `Reading` (`wf_reading.h`) → `SensorTable` records every sensor heard (discovery, replacement candidates) → matched to a `WindfallStation`, which owns entities, freshness windows, ID binding/preferences (`wf_binding`), rain offset/glitch filter (`wf_rain`) and ID-collision detection (`wf_collision`).
- **Compile-time selection via defines set in `__init__.py`**: the radio (`WINDFALL_RADIO_SX126X` / `WINDFALL_RADIO_SX127X` — only the configured radio's header exists in the build) and each protocol (`WINDFALL_PROTOCOL_*`). `FILTER_SOURCE_FILES()` drops sources of protocols not listed in `protocols:`.
- **ESPHome version compatibility**: the radio listener signature changed in 2026.12 (`std::span` vs `std::vector`), and sx127x RSSI in FSK is meaningless before 2026.12. Guard such differences with `ESPHOME_VERSION_CODE >= VERSION_CODE(...)` as in `windfall.h`, since both the minimum and latest versions must compile.
- **Python codegen** (`__init__.py`): the `PROTOCOLS` dict holds per protocol the define, sources, model-name → kind ("family") map, and required radio settings (bitrate, sync word, payload length, frequencies) that final validation checks against the radio's YAML. Platform files (`sensor.py`, `binary_sensor.py`, `text_sensor.py`, `button.py`) attach entities to stations.
- **Adding a protocol**: write a `Protocol` subclass (`wf_protocol.h`) in `proto_<name>.h/.cpp`, add an entry to `PROTOCOLS` in `__init__.py`, register it in the `Windfall` constructor under its define. All protocols share one receive configuration.

## Vendored code

`FineOffsetDecoder.h/.cpp` (and its LICENSE) are vendored **unmodified** from universal-weather-node (MIT, commit `5f3a29c`); do not edit them — adapt in `proto_fine_offset.*` instead. If upstream is deliberately updated, update `tests/vendored.sha256` and `NOTICE`.
