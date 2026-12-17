"""Air conditioner control for the Webasto Cool Top Trail fitted to Zone RV vans, sent by infrared.

The aircon can't report back, so the entity shows what was last sent. A command is sent only
when asked, never at start-up.
"""

import esphome.codegen as cg
from esphome.components import binary_sensor, climate_ir, switch, text, text_sensor, time
import esphome.config_validation as cv

AUTO_LOAD = ["climate_ir"]
DEPENDENCIES = ["remote_transmitter"]

CONF_MAINS_CONNECTED_ID = "mains_connected_id"
CONF_INVERTER_ID = "inverter_id"
CONF_LINK_STATUS_ID = "link_status_id"
CONF_ENABLED_ID = "enabled_id"
CONF_TIME_ID = "time_id"
CONF_STATUS_ID = "status_id"
CONF_VAN_TEMPLATE_ID = "van_template_id"

webasto_ac_ns = cg.esphome_ns.namespace("webasto_ac")
WebastoAC = webasto_ac_ns.class_("WebastoAC", climate_ir.ClimateIR)

CONFIG_SCHEMA = climate_ir.climate_ir_schema(WebastoAC, fixed_temperature_unit="°C").extend(
    {
        cv.Required(CONF_MAINS_CONNECTED_ID): cv.use_id(binary_sensor.BinarySensor),
        cv.Required(CONF_INVERTER_ID): cv.use_id(switch.Switch),
        cv.Required(CONF_LINK_STATUS_ID): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_ENABLED_ID): cv.use_id(switch.Switch),
        cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
        cv.Required(CONF_STATUS_ID): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_VAN_TEMPLATE_ID): cv.use_id(text.Text),
    }
)


async def to_code(config):
    var = await climate_ir.new_climate_ir(config)
    cg.add(var.set_mains_connected(await cg.get_variable(config[CONF_MAINS_CONNECTED_ID])))
    cg.add(var.set_inverter(await cg.get_variable(config[CONF_INVERTER_ID])))
    cg.add(var.set_link_status(await cg.get_variable(config[CONF_LINK_STATUS_ID])))
    cg.add(var.set_enabled(await cg.get_variable(config[CONF_ENABLED_ID])))
    cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))
    cg.add(var.set_status(await cg.get_variable(config[CONF_STATUS_ID])))
    cg.add(var.set_van_template(await cg.get_variable(config[CONF_VAN_TEMPLATE_ID])))
