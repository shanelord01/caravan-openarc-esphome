"""Battery time: how long the battery lasts at current use, and when it is full.

The rules are in estimate.h. This feeds them the readings, keeps the owner's cutoff in flash and
publishes the answer, so the page, the apps and Home Assistant all show the same one.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, number, select, sensor, text_sensor
from esphome.const import (
    CONF_CAPACITY,
    CONF_CURRENT,
    CONF_ID,
    DEVICE_CLASS_DURATION,
    ENTITY_CATEGORY_CONFIG,
    STATE_CLASS_MEASUREMENT,
    UNIT_MINUTE,
    UNIT_PERCENT,
)

AUTO_LOAD = ["number", "sensor", "text_sensor"]

ns = cg.esphome_ns.namespace("battery_time")
BatteryTime = ns.class_("BatteryTime", cg.Component)
Cutoff = ns.class_("Cutoff", number.Number)

CONF_CHARGE = "state_of_charge"
CONF_TYPE = "battery_type"
CONF_CHARGER = "charger_output_current"
CONF_MAINS = "mains_active"
CONF_CAR = "car_active"
CONF_SOLAR = "solar_active"
CONF_SOLAR_LOG = "solar_hourly_log"
CONF_STATUS = "status"
CONF_LEFT = "time_left"
CONF_TO_FULL = "time_to_full"
CONF_CUTOFF = "cutoff"

SOURCES = {
    CONF_CHARGE: sensor.Sensor,
    CONF_CURRENT: sensor.Sensor,
    CONF_CHARGER: sensor.Sensor,
    CONF_CAPACITY: number.Number,
    CONF_TYPE: select.Select,
    CONF_MAINS: binary_sensor.BinarySensor,
    CONF_CAR: binary_sensor.BinarySensor,
    CONF_SOLAR: binary_sensor.BinarySensor,
    CONF_SOLAR_LOG: text_sensor.TextSensor,
}


def _minutes(icon):
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_MINUTE,
        icon=icon,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DURATION,
        state_class=STATE_CLASS_MEASUREMENT,
    )


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(BatteryTime),
        **{cv.Required(key): cv.use_id(kind) for key, kind in SOURCES.items()},
        cv.Required(CONF_STATUS): text_sensor.text_sensor_schema(icon="mdi:battery-clock"),
        cv.Required(CONF_LEFT): _minutes("mdi:battery-arrow-down"),
        cv.Required(CONF_TO_FULL): _minutes("mdi:battery-arrow-up"),
        cv.Required(CONF_CUTOFF): number.number_schema(
            Cutoff,
            unit_of_measurement=UNIT_PERCENT,
            icon="mdi:battery-low",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    for key in SOURCES:
        cg.add(getattr(var, f"set_{key}")(await cg.get_variable(config[key])))
    cg.add(var.set_status(await text_sensor.new_text_sensor(config[CONF_STATUS])))
    cg.add(var.set_time_left(await sensor.new_sensor(config[CONF_LEFT])))
    cg.add(var.set_time_to_full(await sensor.new_sensor(config[CONF_TO_FULL])))
    cutoff = await number.new_number(config[CONF_CUTOFF], min_value=0, max_value=90, step=1)
    cg.add(cutoff.set_parent(var))
    cg.add(var.set_cutoff(cutoff))
