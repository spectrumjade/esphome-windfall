"""Windfall: wireless weather-station sensors (Fine Offset / Ecowitt / Ambient Weather ...)
received with ESPHome's sx126x (SX1262 ...) or sx127x (SX1276 ...) component."""

import copy
import logging

import esphome.codegen as cg
from esphome.components import sx126x, sx127x
import esphome.config_validation as cv
from esphome.const import CONF_DEVICE_ID, CONF_ID, CONF_MODEL, CONF_PROTOCOL
from esphome.core import CORE
import esphome.final_validate as fv

_LOGGER = logging.getLogger(__name__)

CODEOWNERS = ["@spectrumjade"]
MULTI_CONF = False

CONF_SX126X_ID = "sx126x_id"
CONF_SX127X_ID = "sx127x_id"
CONF_PROTOCOLS = "protocols"
CONF_DUMP_RAW = "dump_raw"
CONF_DISCOVERY_LOG_INTERVAL = "discovery_log_interval"
CONF_STATIONS = "stations"
CONF_STATION = "station"
CONF_STATION_ID = "station_id"
CONF_WH24_UNITS = "wh24_units"
CONF_ON_ID_CHANGE = "on_id_change"
CONF_MIN_RSSI = "min_rssi"

windfall_ns = cg.esphome_ns.namespace("windfall")
Windfall = windfall_ns.class_("Windfall", cg.Component)
WindfallStation = windfall_ns.class_("WindfallStation")

# ---- protocols ---------------------------------------------------------------
# Fine Offset: model names (and aliases) -> family code ("kind"). Sensors of the
# same family can replace each other. The decoder names the WH32B "WN32P" and a
# WH65 with the pressure extension "WS69", so the family is what matters.
FINE_OFFSET_MODELS = {
    # 0x24: 7-in-1 arrays (WS-2000 / WS-2902 outdoor array, WH2600, WH3000SE ...)
    "WH65": 0x24,
    "WH65B": 0x24,
    "WS69": 0x24,
    "WH24": 0x24,
    "HP1000": 0x24,
    "WN20": 0x20,
    "WH31": 0x30,
    "WH31E": 0x30,
    "WN31": 0x30,
    "WN30": 0x30,
    "DP50": 0x30,
    "WH31B": 0x37,
    "WN34": 0x34,
    "DP150": 0x34,
    "DP35": 0x34,
    "WN38": 0x38,
    "WH40": 0x40,
    "DP80": 0x40,
    "WH51": 0x51,
    "DP100": 0x51,
    "WH57": 0x57,
    "WH31L": 0x57,
    "DP60": 0x57,
    "WS68": 0x68,
    "WS80": 0x80,
    "WS85": 0x85,
    "WS90": 0x90,
    "WN35": 0x35,
    "DP10": 0x35,
    "WH41": 0x41,
    "WH0290": 0x42,
    "PM25": 0x42,
    "WH43": 0x43,
    "WH45": 0x45,
    "WH0295": 0x45,
    "DP250": 0x45,
    "WH46": 0x46,
    "WH55": 0x55,
    "DP70": 0x55,
    "WH52": 0xA2,
    "LDS01": 0x54,
    # no family byte on the air: type nibble 0xE (indoor, with pressure) / 0xD (outdoor)
    "WH25": 0x25,
    "WH32B": 0x25,
    "WN32B": 0x25,
    "WN32P": 0x25,
    "WH32": 0x32,
    "WN32": 0x32,
    "WN32EP": 0x32,
}
FO_FAMILY_WH65 = 0x24
FO_OPT_WH24_UNITS = 1

PROTOCOLS = {
    "fine_offset": {
        "define": "WINDFALL_PROTOCOL_FINE_OFFSET",
        "sources": ["proto_fine_offset.cpp", "FineOffsetDecoder.cpp"],
        "models": FINE_OFFSET_MODELS,
        # radio settings the protocol needs (checked against the radio's config)
        "bitrate": 17241,
        "sync_value": [0x2D, 0xD4],
        "min_payload_length": 32,  # the longest frame (WS90); WH65 17, WH25 family 8
        "frequencies": [(868_300_000, "EU 868.3 MHz"), (915_000_000, "US 915 MHz")],
    },
}


def FILTER_SOURCE_FILES() -> list[str]:
    """Compile a protocol's sources only when it is enabled."""
    defines = {define.name for define in CORE.defines}
    excluded = []
    for proto in PROTOCOLS.values():
        if proto["define"] not in defines:
            excluded += proto["sources"]
    return excluded


# ---- configuration ----------------------------------------------------------
def _validate_station(config):
    proto = PROTOCOLS[config[CONF_PROTOCOL]]
    model = config[CONF_MODEL].upper()
    if model not in proto["models"]:
        raise cv.Invalid(
            f"Unknown {config[CONF_PROTOCOL]} model '{config[CONF_MODEL]}'. "
            f"Known: {', '.join(sorted(proto['models']))}",
            path=[CONF_MODEL],
        )
    config[CONF_MODEL] = model
    if config[CONF_WH24_UNITS] and proto["models"][model] != FO_FAMILY_WH65:
        raise cv.Invalid(
            "wh24_units applies only to the 0x24 family (WH24 / WH65 / WS69)",
            path=[CONF_WH24_UNITS],
        )
    return config


STATION_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.Required(CONF_ID): cv.declare_id(WindfallStation),
            cv.Optional(CONF_PROTOCOL, default="fine_offset"): cv.one_of(
                *PROTOCOLS, lower=True
            ),
            cv.Required(CONF_MODEL): cv.string_strict,
            # sub-device of the station's entities, see inherit_device()
            cv.Optional(CONF_DEVICE_ID): cv.sub_device_id,
            cv.Optional(CONF_STATION_ID): cv.All(
                cv.hex_int, cv.Range(min=0, max=0xFFFFFF)
            ),
            cv.Optional(CONF_WH24_UNITS, default=False): cv.boolean,
            cv.Optional(CONF_ON_ID_CHANGE, default="suggest"): cv.one_of(
                "suggest", "follow", lower=True
            ),
            cv.Optional(CONF_MIN_RSSI): cv.All(
                cv.float_, cv.Range(min=-140.0, max=-20.0)
            ),
        }
    ),
    _validate_station,
)


def _station_device_id(station_id):
    """The `device_id:` of a station as written in the YAML, or None."""
    hub = (CORE.raw_config or {}).get("windfall")
    stations = hub.get(CONF_STATIONS) if isinstance(hub, dict) else None
    if isinstance(stations, dict):  # a single station without a list
        stations = [stations]
    for station in stations or []:
        if isinstance(station, dict) and str(station.get(CONF_ID)) == str(station_id):
            return station.get(CONF_DEVICE_ID)
    return None


def inherit_device(*keys):
    """Validator for the platforms: entities without a `device_id:` of their own get the
    station's. It must run before the entity schemas, which check that names are unique
    per device; the hub may not be validated by then, hence the raw config."""

    def validator(config):
        if not isinstance(config, dict):
            return config
        device_id = _station_device_id(config.get(CONF_STATION))
        if device_id is None:
            return config
        config = copy.copy(config)
        for key in keys:
            entity = config.get(key)
            if isinstance(entity, dict) and CONF_DEVICE_ID not in entity:
                # a copy: a YAML anchor may share the entity between stations
                entity = copy.copy(entity)
                entity[CONF_DEVICE_ID] = device_id
                config[key] = entity
        return config

    return validator


def _kind(station):
    return PROTOCOLS[station[CONF_PROTOCOL]]["models"][station[CONF_MODEL]]


def _validate_hub(config):
    protocols = config[CONF_PROTOCOLS]
    if len(set(protocols)) != len(protocols):
        raise cv.Invalid("Each protocol may be listed once", path=[CONF_PROTOCOLS])
    seen_ids = {}
    model_only = {}
    for i, st in enumerate(config[CONF_STATIONS]):
        path = [CONF_STATIONS, i]
        if st[CONF_PROTOCOL] not in protocols:
            raise cv.Invalid(
                f"Protocol '{st[CONF_PROTOCOL]}' is not enabled in 'protocols'",
                path=path + [CONF_PROTOCOL],
            )
        key = (st[CONF_PROTOCOL], _kind(st))
        if CONF_STATION_ID in st:
            id_key = key + (st[CONF_STATION_ID],)
            if id_key in seen_ids:
                raise cv.Invalid(
                    f"Station '{st[CONF_ID]}' has the same model and station_id as "
                    f"'{seen_ids[id_key]}'",
                    path=path + [CONF_STATION_ID],
                )
            seen_ids[id_key] = st[CONF_ID]
        else:
            if key in model_only:
                raise cv.Invalid(
                    f"Only one model-only station (without station_id) per model: "
                    f"'{st[CONF_ID]}' and '{model_only[key]}'",
                    path=path,
                )
            model_only[key] = st[CONF_ID]
    return config


# The supported radios: ESPHome component, config key, define for the C++ side.
RADIOS = {
    "sx126x": (CONF_SX126X_ID, sx126x.SX126x, "WINDFALL_RADIO_SX126X"),
    "sx127x": (CONF_SX127X_ID, sx127x.SX127x, "WINDFALL_RADIO_SX127X"),
}


def _choose_radio(config):
    """Use the configured radio component when there is exactly one."""
    if not isinstance(config, dict):
        return config
    given = [name for name, (key, _, _) in RADIOS.items() if key in config]
    if len(given) > 1:
        raise cv.Invalid("Use either sx126x_id or sx127x_id, not both")
    if given:
        return config
    present = [name for name in RADIOS if name in CORE.loaded_integrations]
    if not present:
        raise cv.Invalid(
            "windfall needs a radio: an sx126x (SX1262, e.g. Heltec V3 / V4) or an "
            "sx127x (SX1276, e.g. LilyGO T3) component"
        )
    if len(present) > 1:
        raise cv.Invalid("Both sx126x and sx127x are configured: set sx126x_id or sx127x_id")
    key, cls, _ = RADIOS[present[0]]
    config = dict(config)
    config[key] = cv.use_id(cls)(None)
    return config


def _radio(config):
    """(name, config key) of the radio this hub uses."""
    for name, (key, _, _) in RADIOS.items():
        if key in config:
            return name, key
    raise ValueError("no radio")


CONFIG_SCHEMA = cv.All(
    _choose_radio,
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(Windfall),
            cv.Optional(CONF_SX126X_ID): cv.use_id(sx126x.SX126x),
            cv.Optional(CONF_SX127X_ID): cv.use_id(sx127x.SX127x),
            cv.Optional(CONF_PROTOCOLS, default=["fine_offset"]): cv.All(
                cv.ensure_list(cv.one_of(*PROTOCOLS, lower=True)), cv.Length(min=1)
            ),
            cv.Optional(CONF_DUMP_RAW, default=False): cv.boolean,
            cv.Optional(
                CONF_DISCOVERY_LOG_INTERVAL, default="60s"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_STATIONS, default=[]): cv.ensure_list(STATION_SCHEMA),
        }
    ).extend(cv.COMPONENT_SCHEMA),
    _validate_hub,
    cv.require_esphome_version(2026, 12, 0),
)


def _khz(value):
    """'125_0kHz' -> 125.0"""
    try:
        return float(str(value).lower().replace("khz", "").replace("_", "."))
    except ValueError:
        return None


def _check_sx127x(radio):
    """SX127x specifics. Its FSK bandwidths are single-sided (the filter passes
    +/- the value): 125 kHz there matches 250 kHz on an SX126x."""
    problems = []
    if not radio.get("packet_mode", False):
        problems.append("packet_mode should be true (otherwise no packets are delivered)")
    if radio.get("dio0_pin") is None:
        problems.append("dio0_pin is needed: it signals a received packet")
    bw = _khz(radio.get("bandwidth"))
    if bw is not None and bw < 100:
        problems.append(
            f"bandwidth {bw:g} kHz is narrow for these sensors (single-sided on the SX127x): "
            "use 125_0kHz"
        )
    afc = _khz(radio.get("afc_bandwidth", "50_0kHz"))
    if bw is not None and afc is not None and afc < bw:
        problems.append(
            f"afc_bandwidth {afc:g} kHz is narrower than bandwidth {bw:g} kHz: "
            "use 166_7kHz (AFC runs on every packet)"
        )
    return problems


def _check_radio(config):
    """Warn (not fail) when the radio settings don't suit the enabled protocols."""
    full = fv.full_config.get()
    radio_name, key = _radio(config)
    try:
        path = full.get_path_for_id(config[key])[:-1]
        radio = full.get_config_for_path(path)
    except (KeyError, IndexError):
        return config
    problems = []
    for name in config[CONF_PROTOCOLS]:
        proto = PROTOCOLS[name]
        if str(radio.get("modulation", "")).upper() != "FSK":
            problems.append("modulation should be FSK")
        bitrate = radio.get("bitrate", 0)
        if abs(bitrate - proto["bitrate"]) > proto["bitrate"] * 0.02:
            problems.append(f"bitrate is {bitrate}, the sensors send {proto['bitrate']}")
        if list(radio.get("sync_value", [])) != proto["sync_value"]:
            want = ", ".join(f"0x{b:02X}" for b in proto["sync_value"])
            problems.append(f"sync_value should be [{want}]")
        length = radio.get("payload_length", 0)
        if length == 0:
            problems.append(
                "payload_length is 0 (variable length): use a fixed "
                f"payload_length of {proto['min_payload_length']}"
            )
        elif length < proto["min_payload_length"]:
            problems.append(
                f"payload_length {length} is shorter than the longest frame "
                f"({proto['min_payload_length']} bytes): long frames are cut off"
            )
        if radio.get("crc_enable", False):
            problems.append("crc_enable should be false (the frames carry their own checks)")
        if radio.get("whitening_enable", False):  # sx126x only
            problems.append("whitening_enable should be false")
        if not radio.get("rx_start", True):
            problems.append("rx_start should be true (receive after setup)")
        freq = radio.get("frequency", 0)
        if not any(abs(freq - f) <= 200_000 for f, _ in proto["frequencies"]):
            bands = " or ".join(label for _, label in proto["frequencies"])
            problems.append(f"frequency {freq / 1e6:.3f} MHz is not near {bands}")
    if radio_name == "sx127x":
        problems += _check_sx127x(radio)
    for problem in dict.fromkeys(problems):
        _LOGGER.warning("windfall: %s settings: %s", radio_name, problem)
    return config


FINAL_VALIDATE_SCHEMA = _check_radio


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    name, key = _radio(config)
    cg.add_define(RADIOS[name][2])
    radio = await cg.get_variable(config[key])
    cg.add(var.set_radio(radio))
    for name in config[CONF_PROTOCOLS]:
        cg.add_define(PROTOCOLS[name]["define"])
    cg.add(var.set_dump_raw(config[CONF_DUMP_RAW]))
    cg.add(var.set_discovery_interval(config[CONF_DISCOVERY_LOG_INTERVAL]))
    for st in config[CONF_STATIONS]:
        station = cg.new_Pvariable(st[CONF_ID], var, st[CONF_ID].id)
        cg.add(station.set_protocol_name(st[CONF_PROTOCOL]))
        cg.add(station.set_kind(_kind(st)))
        cg.add(station.set_model(st[CONF_MODEL]))
        if CONF_STATION_ID in st:
            cg.add(station.set_station_id(st[CONF_STATION_ID]))
        if st[CONF_WH24_UNITS]:
            cg.add(station.set_decode_options(FO_OPT_WH24_UNITS))
        cg.add(station.set_follow(st[CONF_ON_ID_CHANGE] == "follow"))
        if CONF_MIN_RSSI in st:
            cg.add(station.set_min_rssi(st[CONF_MIN_RSSI]))
        cg.add(var.add_station(station))
