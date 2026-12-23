import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import CONF_STATION, WindfallStation, inherit_device, windfall_ns

DEPENDENCIES = ["windfall"]

CONF_ACCEPT_REPLACEMENT = "accept_replacement"
CONF_FORGET_LEARNED_ID = "forget_learned_id"

WindfallButton = windfall_ns.class_("WindfallButton", button.Button)
StationAction = windfall_ns.enum("StationAction", is_class=True)

ACTIONS = {
    CONF_ACCEPT_REPLACEMENT: (StationAction.ACCEPT_REPLACEMENT, "mdi:battery-sync"),
    CONF_FORGET_LEARNED_ID: (StationAction.FORGET_LEARNED_ID, "mdi:backup-restore"),
}

CONFIG_SCHEMA = cv.All(
    inherit_device(*ACTIONS),
    cv.Schema(
        {
            cv.Required(CONF_STATION): cv.use_id(WindfallStation),
            **{
                cv.Optional(key): button.button_schema(
                    WindfallButton, entity_category=ENTITY_CATEGORY_CONFIG, icon=icon
                )
                for key, (_, icon) in ACTIONS.items()
            },
        }
    ),
)


async def to_code(config):
    station = await cg.get_variable(config[CONF_STATION])
    for key, (action, _) in ACTIONS.items():
        if key in config:
            btn = await button.new_button(config[key])
            cg.add(btn.set_parent(station))
            cg.add(btn.set_action(action))
