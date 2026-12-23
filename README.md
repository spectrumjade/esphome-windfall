# Windfall

An [ESPHome](https://esphome.io) external component that receives wireless weather-station sensors with
the SX1262 radio of a **Heltec WiFi LoRa 32 V3 or V4** (or the SX1276 of a **LilyGO T3**) and publishes
their values to Home Assistant as
ordinary ESPHome sensors. No console or gateway needed.

The first protocol is **Fine Offset** (FSK, 868 / 915 MHz), the sensors sold as **Ecowitt, Ambient
Weather, Froggit, Misol, Sainlogic, …**. The code is structured so that more protocols can be added.

The decoder comes from [universal-weather-node](https://github.com/franzenhof/universal-weather-node) by
Gerhard Massenbichler (MIT). See [Credits](#credits-and-license).

> **Status:** new. The decoder is checked against published example frames and real frames from upstream's
> users. A WH65-type array (0x24 family) has been received and decoded with real hardware; its wind and rain
> scaling has not been compared with a console yet. Reports are welcome.

- [Hardware and sensors](#hardware-and-sensors)
- [Quick start](#quick-start)
- [Discovery](#discovery)
- [Configuration](#configuration)
- [One device per station](#one-device-per-station)
- [Battery change: a new radio ID](#battery-change-a-new-radio-id)
- [Rain](#rain)
- [WH24 vs. WH65 scaling](#wh24-vs-wh65-scaling)
- [Heltec V4 RF front end](#heltec-v4-rf-front-end)
- [Tuning reception](#tuning-reception)
- [Architecture and adding protocols](#architecture-and-adding-protocols)
- [Development](#development)
- [Credits and license](#credits-and-license)

## Hardware and sensors

| Board | Notes |
|-------|-------|
| Heltec WiFi LoRa 32 **V3** (ESP32-S3 + SX1262) | [`examples/heltec-v3.yaml`](examples/heltec-v3.yaml) |
| Heltec WiFi LoRa 32 **V4** (ESP32-S3R2 + SX1262 + RF front end) | [`examples/heltec-v4.yaml`](examples/heltec-v4.yaml): the front end must be powered, see [below](#heltec-v4-rf-front-end) |
| Built-in OLED (both boards) | [`examples/heltec-v3-oled.yaml`](examples/heltec-v3-oled.yaml), [`examples/heltec-v4-oled.yaml`](examples/heltec-v4-oled.yaml): ESPHome's own `ssd1306_i2c`, not part of the component |
| LilyGO **T3 V1.6.1** (ESP32 + SX1276 + OLED) | [`examples/lilygo-t3-v1.6.1.yaml`](examples/lilygo-t3-v1.6.1.yaml), discovery only: [`examples/lilygo-t3-discovery.yaml`](examples/lilygo-t3-discovery.yaml); see [SX1276 boards](#sx1276-boards) |

Use the band of your sensors: **US 915 MHz** (Ambient Weather and US Ecowitt) or **EU 868.3 MHz**, with a
matching antenna.

Fine Offset sensors (`model:` takes any of the names; aliases in the same row are the same kind):

| Family | Models | Values |
|--------|--------|--------|
| `0x24` | **WH65 / WH65B** (Ambient WS-2000 / WS-2902 array), WS69, WH24, HP1000 | temperature, humidity, wind speed / gust / direction, rain, UV index, illuminance, battery low; WS69: pressure |
| `0x25` (no family byte) | **WH32B** (WS-2000 indoor), WH25, WN32B, WN32P | temperature, humidity, pressure, battery low |
| `0x32` (no family byte) | WH32, WN32, WN32EP | temperature, humidity, battery low |
| `0x30`, `0x37` | WH31 / WH31E / WN31 / WN30 / DP50, WH31B | temperature, humidity, battery low (channel in the logs) |
| `0x80`, `0x90`, `0x85`, `0x68` | WS80, WS90, WS85, WS68 | wind, temperature, humidity, rain, UV, light, battery and super capacitor voltage (by model) |
| `0x40`, `0x20` | WH40, WN20 rain gauges | rain, battery voltage |
| `0x34`, `0x38` | WN34 (DP150 / DP35), WN38 | temperature, battery voltage |
| `0x51`, `0xA2` | WH51 (DP100), WH52 | soil moisture; WH52 also temperature, conductivity |
| `0x57` | WH57 (WH31L, DP60) lightning | strike counter, storm distance |
| `0x41`–`0x46` | WH41, WH0290 (Ambient PM25), WH43, WH45 (DP250), WH46 | PM1 / PM2.5 / PM4 / PM10, CO2, temperature, humidity |
| `0x55`, `0x35`, `0x54` | WH55 leak (DP70), WN35 leaf wetness (DP10), LDS01 distance | leak, leaf wetness, distance |

The `0x24`, `0x25`, `0x32`, `0x30` and `0x37` families send only a one-bit low-battery flag: there is no
voltage or percentage to decode, so `battery_voltage` stays empty for them.

The frames, scalings and caveats are documented upstream in
[`lib/FineOffsetSensorReceiver/README.md`](https://github.com/franzenhof/universal-weather-node/blob/5f3a29c21d05f97f168c375ae1f76fe5c6527bf4/lib/FineOffsetSensorReceiver/README.md).

## Quick start

Requires **ESPHome 2026.12.0 or newer** (the component checks this).

```yaml
external_components:
  - source: github://spectrumjade/esphome-windfall
    components: [windfall]

spi:
  clk_pin: GPIO9
  mosi_pin: GPIO10
  miso_pin: GPIO11

sx126x:
  id: lora
  hw_version: sx1262
  cs_pin: GPIO8
  rst_pin: GPIO12
  busy_pin: GPIO13
  dio1_pin: GPIO14
  modulation: FSK
  frequency: 915000000     # EU: 868300000
  bandwidth: 312_0kHz      # EU: 234_3kHz
  bitrate: 17241
  sync_value: [0x2D, 0xD4]
  payload_length: 32
  crc_enable: false
  preamble_detect: 2
  rx_start: true
  rf_switch: true
  tcxo_voltage: 1_8V

windfall:
  sx126x_id: lora          # no stations yet: discovery mode
```

Flash it, open the logs and continue with [Discovery](#discovery). The full examples have every
entity: [V3](examples/heltec-v3.yaml), [V4](examples/heltec-v4.yaml), [V3 + OLED](examples/heltec-v3-oled.yaml), [V4 + OLED](examples/heltec-v4-oled.yaml).

**Without GitHub** (e.g. the ESPHome add-on in Home Assistant): copy `components/windfall/` to
`/config/esphome/components/windfall/` and use a local source; the path is relative to the YAML file:

```yaml
external_components:
  - source:
      type: local
      path: components
    components: [windfall]
```

The radio is ESPHome's own [`sx126x`](https://esphome.io/components/sx126x/) component (or
[`sx127x`](https://esphome.io/components/sx127x/) for an SX1276, see [SX1276 boards](#sx1276-boards)).
Windfall registers with it as a packet listener, so no `on_packet:` lambda is needed. At validation time
Windfall checks the radio settings against the enabled protocols and **warns** on a mismatch (modulation,
bitrate, sync word, payload length, CRC / whitening, frequency).

## Discovery

With no `stations:`, Windfall runs in **discovery mode**. Each sensor it decodes is logged at INFO
level with its protocol, model, radio ID, channel (if any), RSSI and values, followed by a ready-to-paste
`stations:` entry:

```
[I][windfall]: Found fine_offset WH65, ID 0x5A, RSSI -71.5 dBm (2 frames): temperature 21.3 °C, humidity 55 %, ...
  Add to windfall: stations:
    - id: wh65_5a
      protocol: fine_offset
      model: WH65
      station_id: 0x5A
```

- A sensor is announced only after **2 valid frames** with the same protocol, model and ID, so noise
  isn't reported as a sensor. This matters for the WH25 / WH32 family, whose only check is an 8-bit sum.
- Each sensor is logged at most once per `discovery_log_interval` (default 60 s).
- Neighbours' sensors show up too. Compare the values and RSSI with your console to find yours.
- Once stations are configured, sensors that match no station are logged at DEBUG level.
- `dump_raw: true` logs the hex and RSSI of **every** received packet, decoded or not. Use it for first
  bring-up on a new station.

The WH32B decodes as `WN32P` (same frame), and a WH65 can appear as `WS69`. `model:` accepts any name
of the same family.

## Configuration

```yaml
windfall:
  sx126x_id: lora                 # or sx127x_id; optional when there is only one radio
  protocols: [fine_offset]        # default
  dump_raw: false
  discovery_log_interval: 60s
  stations:
    - id: outdoor                 # permanent: entities hang off this id
      protocol: fine_offset       # default
      model: WH65B                # the kind of sensor this station accepts
      device_id: outdoor_device   # optional: sub-device for all its entities, see below
      station_id: 0x5A            # current radio ID; omit = match on model only
      wh24_units: false           # 0x24 family only, see "WH24 vs. WH65"
      on_id_change: suggest       # suggest (default) | follow
      min_rssi: -110              # optional coarse neighbour filter (dBm), off by default
```

A **station is a logical sensor**. Its `id` and its entities are permanent; the radio ID is only its
current binding, which changes after a battery change (see below).

| Option | Description |
|--------|-------------|
| `model` | Required. Sensors of the same kind (Fine Offset: the same family) can replace each other. |
| `station_id` | The radio ID as discovery prints it. Without it the station is **model-only**: it takes any sensor of that model. Use model-only only when yours is the only sensor of that model in range (check with discovery). A neighbour's identical sensor would be mixed in. |
| `device_id` | A sub-device from `esphome: devices:` for all of the station's entities, see [One device per station](#one-device-per-station). |
| `on_id_change` | `suggest`: a battery change is offered as a replacement candidate and nothing is re-bound until you press *accept replacement*. `follow`: a single candidate is adopted automatically, under exactly the same conditions. |
| `min_rssi` | Frames weaker than this are ignored for this station. Signal strength varies by ±5–10 dB, so set it well below your sensor's usual value. It can't separate two equally strong transmitters. |

Entities (all optional; each platform takes `station:`):

| Platform | Keys |
|----------|------|
| `sensor` | `temperature` (°C), `humidity` (%), `pressure` (hPa, station pressure), `wind_speed`, `wind_gust` (m/s), `wind_direction` (°), `rain_total` (mm), `uv_index`, `illuminance` (lx), `battery_voltage` (V), `supercap_voltage` (V), `pm_1_0`, `pm_2_5`, `pm_4_0`, `pm_10_0` (µg/m³), `co2` (ppm), `soil_moisture`, `leaf_wetness` (%), `conductivity` (µS/cm), `distance` (mm), `lightning_count`, `lightning_distance` (km), `rssi` (dBm) |
| `binary_sensor` | `battery_low`, `leak`, `id_collision` |
| `text_sensor` | `radio_id` (the current binding), `replacement_candidate` |
| `button` | `accept_replacement`, `forget_learned_id` |

Values are published in metric / SI units with the matching `device_class` and `state_class`, and Home
Assistant converts them for display (°F, mph, inHg, in). When a station has been silent for longer than
its **freshness window** (2.5 × the model's send interval, at least 5 minutes; e.g. WH65 16 s → 5 min),
its measurements and RSSI are published as **unknown** instead of repeating old values.

Windfall doesn't compute anything Home Assistant already provides: derived weather values (dew point,
feels-like), sun, history, uploads to weather services, MQTT.

## One device per station

By default the entities belong to the ESPHome node itself. To show each station as its own device in Home
Assistant, declare ESPHome [sub-devices](https://esphome.io/components/esphome/#sub-devices) and give each
station a `device_id`:

```yaml
esphome:
  devices:
    - id: outdoor_device
      name: Outdoor Array
      relation: via               # separate hardware, reached through this node

windfall:
  stations:
    - id: outdoor
      model: WH65B
      device_id: outdoor_device
```

All `platform: windfall` entities of the station inherit it. A `device_id:` on a single entity overrides
it. Names only have to be unique per device, so two stations can both have a `Temperature`.

**Changing an existing node:** Home Assistant recognises an entity that moved to another device by its
name. Keep the entity names unchanged when you add `device_id`, otherwise they appear as new entities.

## Battery change: a new radio ID

Many Fine Offset sensors pick a new **8-bit radio ID on every battery change** (WH65 and WH31 for sure;
the WH32B also has an 8-bit ID). Nothing in the frame identifies the physical unit, so Windfall follows
upstream's approach and does **not** guess from RSSI.

1. **Replacement candidate.** A station is *silent* when nothing has arrived within its freshness
   window. While it's silent, a sensor qualifies as its replacement if all of these hold:
   - it is of the same kind;
   - it isn't bound to another station;
   - it has sent at least 2 valid frames and was heard recently;
   - it was **first heard after the station's last packet**. A sensor that was already sending while
     the station still spoke is a neighbour.

   If there is **exactly one** candidate, its ID appears in the `replacement_candidate` text sensor and a
   WARNING is logged. With several candidates nothing is offered (the list is logged). Set `station_id`
   by hand then.
2. **Accept.** Press the station's `accept_replacement` button (it does nothing without a single
   candidate), or use `on_id_change: follow`. The station keeps its entities and history; only
   `radio_id` changes.
3. **Saved.** The learned ID is saved to flash (NVS), together with the YAML `station_id` at that time and
   the [rain offset](#rain). On every boot:
   - nothing saved → the YAML `station_id` is used;
   - saved, and the YAML already says the learned ID → it's used silently (you updated the YAML);
   - saved, and the YAML still says the old ID → the learned ID is used and a **boot WARNING** says
     *the radio ID changed from X to Y (likely a battery change); update `station_id: Y` in the YAML to
     silence this warning*;
   - saved, but the YAML names some other ID → you changed the config on purpose: **the YAML wins** and
     the saved record is cleared (rain offset 0).
4. **Forget.** `forget_learned_id` clears the saved record and returns to the YAML `station_id`.

**Model-only stations** (no `station_id`) take any sensor of their model. A new ID is adopted
automatically after 2 frames and treated as an adoption for the rain handling.

### ID collision

A neighbour's sensor of the same kind can end up with the same 8-bit ID as yours. Then the two sets of
values alternate. For models with a fixed send interval, Windfall watches the timing. One sensor never
sends two packets closer than 0.75 × its interval. If at least **5** such gaps occur within the last
hour and they make up at least **20 %** of the packets, the `id_collision` binary sensor turns on and a
WARNING is logged. It clears after an hour without such gaps.

**Fix:** re-insert your sensor's battery so it picks a new ID, then accept it as the replacement. Models
whose interval varies (WS85, WS90, WH51, WH52, WH57, WN35, LDS01, the air-quality sensors) aren't
checked.

## Rain

`rain_total` is published in **mm** with `device_class: precipitation` and `state_class: total_increasing`.

**Published value = the sensor's own counter + a per-station offset.** The counter lives in the sensor
(WH65: 16 bit × 0.254 mm, wraps after ~16.6 m; WS90 / WH40: 0.1 mm), so a node reboot needs no special
handling: rain that fell while the node was down arrives with the next packet.

The offset is normally 0. It changes only in these cases:

- **ID adoption** (accept, `follow`, or a model-only station seeing a new ID). If the new sensor's
  counter is ≤ 1 mm, this is a genuine battery reset: the offset is 0 and Home Assistant sees a meter
  reset. If it's clearly higher (not a fresh reset, or possibly the wrong sensor), the offset is set so the
  total continues smoothly from the last published value, with no phantom rain. This is logged. (If
  nothing was published since the node booted, the offset is 0 and that's logged too.)
- **The sensor's counter restarts** (battery reset to 0 or the 16-bit wrap): the offset returns to 0,
  so the published value drops to the counter and Home Assistant counts a new meter cycle.
- **A confirmed drop to a value clearly above 0**: the offset is re-based so the total doesn't drop.

The offset is saved with the learned-ID record and written to flash only when it changes, which is rare.

**Glitch filter.** A decrease is accepted at once only if the new value is near 0 (≤ 1 mm). Otherwise it
must be confirmed by the next frame. An increase larger than plausible rain (5 mm, or 2 mm/min since
the last accepted value, whichever is more) also needs the next frame to confirm it. A held value is
never published, and a glitch followed by a normal frame is simply dropped.

**How Home Assistant treats it.** The Home Assistant docs for `total_increasing`
([sensor entity](https://contributors.home-assistant.io/core/entities/sensor/),
[long-term statistics](https://contributors.home-assistant.io/data/reference/statistics/)) say:
- a decreasing value is interpreted as the start of a new meter cycle;
- the new cycle *"also counts from 0, so the first value after the drop is added in full"*;
- *"A drop of less than 10% is treated as noise, not as a reset."*

A battery reset or the 16-bit wrap drops the value far more than 10 %, so Home Assistant counts it
correctly (verified for the wrap in [`tests/test_rain.cpp`](tests/test_rain.cpp)). The offset rules above
never produce a small drop. While a station is silent `rain_total` is *unknown*. When it comes back,
the next value is compared with the last one before the gap.

**Rain today, per hour, rate.** Windfall doesn't compute these. Use Home Assistant helpers (UI or YAML):

```yaml
utility_meter:
  rain_today:
    source: sensor.rain_total
    cycle: daily
    periodically_resetting: true   # the default: tolerates the counter resets above
  rain_this_hour:
    source: sensor.rain_total
    cycle: hourly

sensor:
  - platform: derivative           # rain rate in mm/h
    source: sensor.rain_total
    name: Rain rate
    unit_time: h
    time_window: "00:15:00"
    round: 1
```

The derivative shows a negative spike when the counter resets. Clamp it in a template sensor if that
matters to you.

## WH24 vs. WH65 scaling

The `0x24` family exists in two hardware generations with different scalings that **cannot be told
apart on the air** (only by the preamble length, which the SX1262 doesn't report):

| | Wind step | Rain per count |
|-|-----------|----------------|
| **WH65 / WH65B / WS69** (default; current stations like the WS-2000 / WS-2902) | 0.51 m/s (mean sent × 8) | 0.254 mm (0.01 in) |
| **WH24 / HP1000** (older arrays) | 1.12 m/s | 0.3 mm |

If your wind and rain read about 2.2× and 1.18× too low compared with the console, set
`wh24_units: true` on that station. Discovery always prints the WH65 reading.

## Heltec V4 RF front end

The V4 has an RF front-end module (PA + LNA) between the SX1262 and the antenna. It must be **powered and
set to receive**, or reception is poor or absent. There are two revisions:

| Pin | Function | V4.2 (GC1109) | V4.3 (KCT8103L) |
|-----|----------|---------------|-----------------|
| GPIO7 | front-end supply | HIGH | HIGH |
| GPIO2 | front-end enable (CSD) | HIGH | HIGH |
| GPIO46 | GC1109 PA mode (CPS) | **LOW** (receive) | – |
| GPIO5 | KCT8103L RX path (CTX) | – | **LOW** (LNA) |
| DIO2 | TX/RX select | `rf_switch: true` | `rf_switch: true` |

[`examples/heltec-v4.yaml`](examples/heltec-v4.yaml) detects the revision as upstream does: with GPIO7
on, GPIO2 read as an input is HIGH on the V4.3. Only that revision's control pin is driven. The order
at boot:

| `on_boot` / setup priority | What happens |
|---|---|
| 900 | Detect the revision, drive its control pin LOW (before ESPHome sets up the outputs) |
| 800 | ESPHome sets up the GPIO7 / GPIO2 outputs |
| 700 | GPIO7 and GPIO2 on |
| 400 | `sx126x` setup |

The board support lives in the example, not in the component. The V3 needs none of this. With the V4's
LNA, RSSI readings are about 20 dB higher than on a V3.

## Tuning reception

- **Frequency.** Sensors are often a few tens of kHz off nominal. If reception is weak, try the
  `sx126x` `frequency` ±20–50 kHz (e.g. 914.98 / 915.02 MHz, EU 868.26 / 868.28 MHz) and compare the
  RSSI and packet rate.
- **Filter width.** `bandwidth: 312_0kHz` (US default) tolerates more frequency error. `234_3kHz`
  (EU default) is about 1 dB more sensitive. Wider filters let in more noise.
- **Antenna.** Use one made for your band (915 vs. 868 MHz), vertical, away from metal and the ESP32.
- `dump_raw: true` shows whether anything arrives at all, even frames that don't decode.

## SX1276 boards

Boards with an SX1276 (SX127x) radio, such as the LilyGO T3, work through ESPHome's `sx127x` component:
use `sx127x_id` instead of `sx126x_id`
([`examples/lilygo-t3-v1.6.1.yaml`](examples/lilygo-t3-v1.6.1.yaml)). Not tested with real sensors yet.
Compared with the SX1262 boards:

- **Bandwidth is single-sided** on the SX127x: `bandwidth: 125_0kHz` passes ±125 kHz, about what
  `234_3kHz`–`312_0kHz` (total) are on the SX1262. `bitsync: true`, `packet_mode: true` and a
  `dio0_pin` are required.
- **AFC.** The SX127x runs automatic frequency correction on every packet with its own filter
  (`afc_bandwidth`). The chip's default of 50 kHz is narrower than the signal, which may cost range: set
  `afc_bandwidth: 166_7kHz`.
- **RSSI** is read after the packet, so it may show the noise floor rather than the sensor's signal.
- **Range.** No front-end amplifier, unlike the Heltec V4.

Windfall warns at compile time about a narrow `bandwidth` or `afc_bandwidth`.

## Architecture and adding protocols

```
components/windfall/
  __init__.py, sensor.py, binary_sensor.py, text_sensor.py, button.py   ESPHome config + codegen
  windfall.h/.cpp            hub: sx126x / sx127x listener, dispatch to protocols, discovery
  windfall_station.h/.cpp    station: entities, freshness, binding, preferences
  wf_reading.h               protocol-neutral Reading (measurements, flags, ID, RSSI)
  wf_protocol.h              Protocol interface: decode(), same_kind(), nominal / fixed interval, format_id()
  wf_sensor_table.*          every sensor heard recently (discovery, candidates)
  wf_binding.*               saved-ID boot rules, replacement candidate
  wf_rain.*                  rain offset + glitch filter
  wf_collision.*             ID collision detector
  proto_fine_offset.*        Fine Offset adapter (FoFrame -> Reading)
  FineOffsetDecoder.*        vendored upstream decoder (unmodified) + FineOffsetDecoder.LICENSE
```

The `wf_*` files and the protocol adapters are plain C++ without ESPHome, so they're unit-tested on the
host. ESPHome copies only the top-level sources of an external component, so the files aren't in
subdirectories.

To add a protocol:
1. Write a `Protocol` subclass `proto_<name>.h/.cpp`.
2. Add an entry to `PROTOCOLS` in `__init__.py` (models → kind, the define, its sources, the radio
   settings it needs).
3. Register it in the `Windfall` constructor under its define.

A protocol is compiled only when it is listed in `protocols:`. All protocols share one receive
configuration. Protocols that need other radio settings or frequency hopping (e.g. Davis) are out of
scope for now. They would need their own receive path, which the hub / protocol split leaves room for.

## Development

```sh
# host unit tests (no ESPHome needed)
cmake -S tests -B build/tests && cmake --build build/tests && ctest --test-dir build/tests --output-on-failure

# compile an example against this checkout
python3 scripts/localize_example.py examples/heltec-v4.yaml build/esphome
esphome compile build/esphome/heltec-v4.yaml
```

Tests: the decoder (upstream's vectors plus hand-checked WH65 and WH32B frames), the `FoFrame` →
`Reading` mapping, the boot rules and replacement candidate, the collision detector and the rain logic.
CI ([`.github/workflows/ci.yml`](.github/workflows/ci.yml)) runs them. It also runs `esphome config` and
`esphome compile` on every example, with the pinned minimum ESPHome (2026.12.0) and with the latest
release. A non-blocking pre-release job gives early warning of `sx126x` / `sx127x` API changes.

## Credits and license

The Fine Offset decoder (`FineOffsetDecoder.h/.cpp`, vendored unmodified) and the logic behind the
battery-change re-binding, the reception watchdog's ID-collision detection, the freshness windows and the
rain filtering come from **[universal-weather-node](https://github.com/franzenhof/universal-weather-node)
by Gerhard Massenbichler**, MIT license, commit `5f3a29c21d05f97f168c375ae1f76fe5c6527bf4`. Many thanks!
Upstream in turn thanks the rtl_433 contributors whose protocol documentation the decoder is built from
(no rtl_433 code is included).

Windfall is MIT licensed ([LICENSE](LICENSE)). See [NOTICE](NOTICE) for exactly what was taken from
upstream.
