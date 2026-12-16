import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number

from . import RedarcRbus, redarc_rbus_ns

CODEOWNERS = ["@duarte-hub"]

CONF_REDARC_RBUS_ID = "redarc_rbus_id"

RedarcRbusSetting = redarc_rbus_ns.class_(
    "RedarcRbusSetting", number.Number, cg.Component
)

BROADCAST = 0xFF

# Settings the RedVision display changes, sent the way it sends them: RBUS Parameter Set,
# broadcast, index 255. Raw value = value x scale. Read-back (pgn, shift, bits) where the system
# streams the value; settings without one keep the last value the system accepted.
SETTINGS = {
    # Charger settings > Auxiliary battery settings.
    "battery_capacity": dict(spn=18, scale=1, readback=(127232, 8, 16), unit="Ah",
                             min=5, max=2000, step=5, icon="mdi:battery"),
    "battery_current_limit": dict(spn=20, scale=1, readback=(127232, 32, 8), unit="A",
                                  min=1, max=250, step=1, icon="mdi:current-dc"),
    "low_soc_alarm": dict(spn=65, scale=1, readback=(127242, 8, 8), unit="%",
                          min=0, max=100, step=1, icon="mdi:battery-alert"),
    "low_voltage_alarm": dict(spn=66, scale=1000, readback=(127242, 16, 16), unit="V",
                              min=9, max=15, step=0.1, icon="mdi:battery-alert"),
    # Charger settings > BMS settings. No read-back found.
    "vehicle_current_limit": dict(spn=389, scale=1, readback=None, unit="A",
                                  min=1, max=100, step=1, icon="mdi:car-battery"),
    "ac_current_limit": dict(spn=425, scale=10, readback=None, unit="A",
                             min=1, max=30, step=0.5, icon="mdi:power-plug"),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_REDARC_RBUS_ID): cv.use_id(RedarcRbus),
        **{
            cv.Optional(key): number.number_schema(
                RedarcRbusSetting, unit_of_measurement=s["unit"], icon=s["icon"],
                entity_category="config",
            ).extend(cv.COMPONENT_SCHEMA)
            for key, s in SETTINGS.items()
        },
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_REDARC_RBUS_ID])
    for key, s in SETTINGS.items():
        if key not in config:
            continue
        var = await number.new_number(
            config[key], min_value=s["min"], max_value=s["max"], step=s["step"]
        )
        await cg.register_component(var, config[key])
        cg.add(var.set_parent(parent))
        cg.add(var.set_spn(s["spn"]))
        cg.add(var.set_index(255))
        cg.add(var.set_destination(0, BROADCAST))
        cg.add(var.set_scale(s["scale"]))
        if s["readback"]:
            pgn, shift, bits = s["readback"]
            cg.add(var.set_readback(True))
            cg.add(parent.add_listener(var, pgn, shift, bits, 0, 0, 0))
