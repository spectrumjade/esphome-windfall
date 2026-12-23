import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_CO2,
    CONF_HUMIDITY,
    CONF_ILLUMINANCE,
    CONF_PM_1_0,
    CONF_PM_2_5,
    CONF_PM_4_0,
    CONF_PM_10_0,
    CONF_PRESSURE,
    CONF_TEMPERATURE,
    DEVICE_CLASS_ATMOSPHERIC_PRESSURE,
    DEVICE_CLASS_CARBON_DIOXIDE,
    DEVICE_CLASS_CONDUCTIVITY,
    DEVICE_CLASS_DISTANCE,
    DEVICE_CLASS_HUMIDITY,
    DEVICE_CLASS_ILLUMINANCE,
    DEVICE_CLASS_MOISTURE,
    DEVICE_CLASS_PM1,
    DEVICE_CLASS_PM4,
    DEVICE_CLASS_PM10,
    DEVICE_CLASS_PM25,
    DEVICE_CLASS_PRECIPITATION,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    DEVICE_CLASS_WIND_DIRECTION,
    DEVICE_CLASS_WIND_SPEED,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_MEASUREMENT_ANGLE,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_CELSIUS,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_DEGREES,
    UNIT_HECTOPASCAL,
    UNIT_KILOMETER,
    UNIT_LUX,
    UNIT_METER_PER_SECOND,
    UNIT_MICROGRAMS_PER_CUBIC_METER,
    UNIT_MICROSIEMENS_PER_CENTIMETER,
    UNIT_MILLIMETER,
    UNIT_PARTS_PER_MILLION,
    UNIT_PERCENT,
    UNIT_VOLT,
)

from . import CONF_STATION, WindfallStation, inherit_device, windfall_ns

DEPENDENCIES = ["windfall"]

CONF_RSSI = "rssi"
CONF_UV_INDEX = "uv_index"


def _s(unit, decimals, device_class=None, state_class=STATE_CLASS_MEASUREMENT, **kw):
    args = {
        "accuracy_decimals": decimals,
        "state_class": state_class,
    }
    if unit:
        args["unit_of_measurement"] = unit
    if device_class:
        args["device_class"] = device_class
    args.update(kw)
    return sensor.sensor_schema(**args)


# YAML key -> (C++ Measurement, schema). Metric / SI units; Home Assistant converts for display.
MEASUREMENTS = {
    CONF_TEMPERATURE: ("M_TEMPERATURE", _s(UNIT_CELSIUS, 1, DEVICE_CLASS_TEMPERATURE)),
    CONF_HUMIDITY: ("M_HUMIDITY", _s(UNIT_PERCENT, 0, DEVICE_CLASS_HUMIDITY)),
    CONF_PRESSURE: (
        "M_PRESSURE",
        _s(UNIT_HECTOPASCAL, 1, DEVICE_CLASS_ATMOSPHERIC_PRESSURE),
    ),
    "wind_speed": ("M_WIND_SPEED", _s(UNIT_METER_PER_SECOND, 1, DEVICE_CLASS_WIND_SPEED)),
    "wind_gust": ("M_WIND_GUST", _s(UNIT_METER_PER_SECOND, 1, DEVICE_CLASS_WIND_SPEED)),
    "wind_direction": (
        "M_WIND_DIRECTION",
        _s(
            UNIT_DEGREES,
            0,
            DEVICE_CLASS_WIND_DIRECTION,
            STATE_CLASS_MEASUREMENT_ANGLE,
        ),
    ),
    "rain_total": (
        "M_RAIN_TOTAL",
        _s(
            UNIT_MILLIMETER,
            2,
            DEVICE_CLASS_PRECIPITATION,
            STATE_CLASS_TOTAL_INCREASING,
        ),
    ),
    CONF_UV_INDEX: ("M_UV_INDEX", _s(None, 1, icon="mdi:sun-wireless")),
    CONF_ILLUMINANCE: ("M_ILLUMINANCE", _s(UNIT_LUX, 0, DEVICE_CLASS_ILLUMINANCE)),
    "battery_voltage": (
        "M_BATTERY_VOLTAGE",
        _s(
            UNIT_VOLT,
            2,
            DEVICE_CLASS_VOLTAGE,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    "supercap_voltage": (
        "M_SUPERCAP_VOLTAGE",
        _s(
            UNIT_VOLT,
            1,
            DEVICE_CLASS_VOLTAGE,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    CONF_PM_1_0: ("M_PM1", _s(UNIT_MICROGRAMS_PER_CUBIC_METER, 1, DEVICE_CLASS_PM1)),
    CONF_PM_2_5: ("M_PM2_5", _s(UNIT_MICROGRAMS_PER_CUBIC_METER, 1, DEVICE_CLASS_PM25)),
    CONF_PM_4_0: ("M_PM4", _s(UNIT_MICROGRAMS_PER_CUBIC_METER, 1, DEVICE_CLASS_PM4)),
    CONF_PM_10_0: ("M_PM10", _s(UNIT_MICROGRAMS_PER_CUBIC_METER, 1, DEVICE_CLASS_PM10)),
    CONF_CO2: ("M_CO2", _s(UNIT_PARTS_PER_MILLION, 0, DEVICE_CLASS_CARBON_DIOXIDE)),
    "soil_moisture": ("M_SOIL_MOISTURE", _s(UNIT_PERCENT, 0, DEVICE_CLASS_MOISTURE)),
    "leaf_wetness": ("M_LEAF_WETNESS", _s(UNIT_PERCENT, 0, icon="mdi:leaf")),
    "conductivity": (
        "M_CONDUCTIVITY",
        _s(UNIT_MICROSIEMENS_PER_CENTIMETER, 0, DEVICE_CLASS_CONDUCTIVITY),
    ),
    "distance": ("M_DISTANCE", _s(UNIT_MILLIMETER, 0, DEVICE_CLASS_DISTANCE)),
    "lightning_count": (
        "M_LIGHTNING_COUNT",
        _s(None, 0, state_class=STATE_CLASS_TOTAL_INCREASING, icon="mdi:flash"),
    ),
    "lightning_distance": (
        "M_LIGHTNING_DISTANCE",
        _s(UNIT_KILOMETER, 0, DEVICE_CLASS_DISTANCE),
    ),
}

CONFIG_SCHEMA = cv.All(
    inherit_device(*MEASUREMENTS, CONF_RSSI),
    cv.Schema(
        {
            cv.Required(CONF_STATION): cv.use_id(WindfallStation),
            **{cv.Optional(key): schema for key, (_, schema) in MEASUREMENTS.items()},
            cv.Optional(CONF_RSSI): _s(
                UNIT_DECIBEL_MILLIWATT,
                1,
                DEVICE_CLASS_SIGNAL_STRENGTH,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
        }
    ),
)


async def to_code(config):
    station = await cg.get_variable(config[CONF_STATION])
    for key, (measurement, _) in MEASUREMENTS.items():
        if key in config:
            sens = await sensor.new_sensor(config[key])
            cg.add(station.set_sensor(getattr(windfall_ns, measurement), sens))
    if CONF_RSSI in config:
        sens = await sensor.new_sensor(config[CONF_RSSI])
        cg.add(station.set_rssi_sensor(sens))
