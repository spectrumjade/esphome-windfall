import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import CONF_STATION, WindfallStation, inherit_device

DEPENDENCIES = ["windfall"]

CONF_RADIO_ID = "radio_id"
CONF_REPLACEMENT_CANDIDATE = "replacement_candidate"

CONFIG_SCHEMA = cv.All(
    inherit_device(CONF_RADIO_ID, CONF_REPLACEMENT_CANDIDATE),
    cv.Schema(
        {
            cv.Required(CONF_STATION): cv.use_id(WindfallStation),
            cv.Optional(CONF_RADIO_ID): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:identifier",
            ),
            cv.Optional(CONF_REPLACEMENT_CANDIDATE): text_sensor.text_sensor_schema(
                entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
                icon="mdi:battery-sync",
            ),
        }
    ),
)


async def to_code(config):
    station = await cg.get_variable(config[CONF_STATION])
    if CONF_RADIO_ID in config:
        sens = await text_sensor.new_text_sensor(config[CONF_RADIO_ID])
        cg.add(station.set_radio_id_text_sensor(sens))
    if CONF_REPLACEMENT_CANDIDATE in config:
        sens = await text_sensor.new_text_sensor(config[CONF_REPLACEMENT_CANDIDATE])
        cg.add(station.set_replacement_candidate_text_sensor(sens))
