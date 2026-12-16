import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import datetime

from . import RedarcRbus, redarc_rbus_ns

CODEOWNERS = ["@duarte-hub"]

CONF_REDARC_RBUS_ID = "redarc_rbus_id"

RedarcRbusSettingTime = redarc_rbus_ns.class_(
    "RedarcRbusSettingTime", datetime.TimeEntity, cg.Component
)

BROADCAST = 0xFF

# Charger settings > BMS settings > Night mode times: hour to the SPN, minute to the next one,
# broadcast, index 255, as the display sends them. No read-back found.
SETTINGS = {
    "night_mode_start": dict(spn=374),
    "night_mode_end": dict(spn=376),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_REDARC_RBUS_ID): cv.use_id(RedarcRbus),
        **{
            cv.Optional(key): datetime.time_schema(RedarcRbusSettingTime).extend(
                cv.COMPONENT_SCHEMA
            )
            for key, s in SETTINGS.items()
        },
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_REDARC_RBUS_ID])
    for key, s in SETTINGS.items():
        if key not in config:
            continue
        var = await datetime.new_datetime(config[key])
        await cg.register_component(var, config[key])
        cg.add(var.set_parent(parent))
        cg.add(var.set_spn(s["spn"]))
        cg.add(var.set_index(255))
        cg.add(var.set_destination(0, BROADCAST))
