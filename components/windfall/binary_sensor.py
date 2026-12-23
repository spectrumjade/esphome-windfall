import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_BATTERY,
    DEVICE_CLASS_MOISTURE,
    DEVICE_CLASS_PROBLEM,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

from . import CONF_STATION, WindfallStation, inherit_device

DEPENDENCIES = ["windfall"]

CONF_BATTERY_LOW = "battery_low"
CONF_LEAK = "leak"
CONF_ID_COLLISION = "id_collision"

CONFIG_SCHEMA = cv.All(
    inherit_device(CONF_BATTERY_LOW, CONF_LEAK, CONF_ID_COLLISION),
    cv.Schema(
        {
            cv.Required(CONF_STATION): cv.use_id(WindfallStation),
            cv.Optional(CONF_BATTERY_LOW): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_BATTERY,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
            cv.Optional(CONF_LEAK): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_MOISTURE,
            ),
            cv.Optional(CONF_ID_COLLISION): binary_sensor.binary_sensor_schema(
                device_class=DEVICE_CLASS_PROBLEM,
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
            ),
        }
    ),
)


async def to_code(config):
    station = await cg.get_variable(config[CONF_STATION])
    for key, setter in (
        (CONF_BATTERY_LOW, "set_battery_low_binary_sensor"),
        (CONF_LEAK, "set_leak_binary_sensor"),
        (CONF_ID_COLLISION, "set_id_collision_binary_sensor"),
    ):
        if key in config:
            sens = await binary_sensor.new_binary_sensor(config[key])
            cg.add(getattr(station, setter)(sens))
