"""Ruuvi temperatures: RuuviTags in the fridge, the freezer, inside the van or anywhere else.

A tag broadcasts its readings about every 1.3 seconds (Ruuvi data format 5). This only listens, so
it needs no Bluetooth connection and the display keeps the unit's one.

ESPHome's own ruuvitag component fixes each tag's address when the firmware is built. Here a text
entity holds it, so the owner picks a tag on the page. The text is the address, a space, what the
sensor is for (fridge, freezer, inside or custom) and, for custom, a space and its name. Empty
means no sensor. A tag not heard for `timeout` reads unknown, so an old temperature never passes
for a current one, and "last heard" says how long it has been.

  ruuvi_temps:
    timeout: 10min
    found: {name: "Temperature Sensors Found"}
    sensors:                             # up to 4
      - setup_id: temperature_sensor_1   # the text entity
        temperature: {name: "Temperature 1"}
        last_heard: {name: "Temperature 1 Last Heard"}
        signal: {name: "Temperature 1 Signal"}
        battery_voltage: {name: "Temperature 1 Sensor Battery"}
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import ble_device_base, sensor, text, text_sensor
from esphome.const import (
    CONF_BATTERY_VOLTAGE,
    CONF_ID,
    CONF_SENSORS,
    CONF_TEMPERATURE,
    CONF_TIMEOUT,
    DEVICE_CLASS_SIGNAL_STRENGTH,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    UNIT_CELSIUS,
    UNIT_DECIBEL_MILLIWATT,
    UNIT_SECOND,
    UNIT_VOLT,
)

DEPENDENCIES = ["esp32_ble_tracker"]
AUTO_LOAD = ["ble_device_base", "sensor", "text", "text_sensor"]

CONF_FOUND = "found"
CONF_LAST_HEARD = "last_heard"
CONF_SETUP_ID = "setup_id"
CONF_SIGNAL = "signal"

ruuvi_temps_ns = cg.esphome_ns.namespace("ruuvi_temps")
RuuviTemps = ruuvi_temps_ns.class_("RuuviTemps", cg.Component, ble_device_base.ESPBTDeviceListener)
Place = ruuvi_temps_ns.class_("Place")

PLACE_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(Place),
        cv.Required(CONF_SETUP_ID): cv.use_id(text.Text),
        cv.Required(CONF_TEMPERATURE): sensor.sensor_schema(
            unit_of_measurement=UNIT_CELSIUS,
            accuracy_decimals=1,
            device_class=DEVICE_CLASS_TEMPERATURE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
        cv.Optional(CONF_LAST_HEARD): sensor.sensor_schema(
            unit_of_measurement=UNIT_SECOND,
            icon="mdi:bluetooth-audio",
            accuracy_decimals=0,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_SIGNAL): sensor.sensor_schema(
            unit_of_measurement=UNIT_DECIBEL_MILLIWATT,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_SIGNAL_STRENGTH,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_BATTERY_VOLTAGE): sensor.sensor_schema(
            unit_of_measurement=UNIT_VOLT,
            accuracy_decimals=2,
            device_class=DEVICE_CLASS_VOLTAGE,
            state_class=STATE_CLASS_MEASUREMENT,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    }
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(RuuviTemps),
            cv.Optional(CONF_TIMEOUT, default="10min"): cv.All(
                cv.positive_time_period_milliseconds, cv.Range(min=cv.TimePeriod(minutes=1))
            ),
            cv.Optional(CONF_FOUND): text_sensor.text_sensor_schema(
                icon="mdi:bluetooth-audio", entity_category=ENTITY_CATEGORY_DIAGNOSTIC
            ),
            cv.Required(CONF_SENSORS): cv.All(cv.ensure_list(PLACE_SCHEMA), cv.Length(min=1, max=4)),
        }
    )
    .extend(ble_device_base.BLE_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = await ble_device_base.new_ble_device_component(config)
    cg.add(var.set_timeout_ms(config[CONF_TIMEOUT]))
    if CONF_FOUND in config:
        cg.add(var.set_found(await text_sensor.new_text_sensor(config[CONF_FOUND])))
    for number, conf in enumerate(config[CONF_SENSORS], 1):
        p = cg.new_Pvariable(conf[CONF_ID], number, await cg.get_variable(conf[CONF_SETUP_ID]))
        for key, setter in (
            (CONF_TEMPERATURE, p.set_temperature),
            (CONF_LAST_HEARD, p.set_last_heard),
            (CONF_SIGNAL, p.set_signal),
            (CONF_BATTERY_VOLTAGE, p.set_battery),
        ):
            if key in conf:
                cg.add(setter(await sensor.new_sensor(conf[key])))
        cg.add(var.add_place(p))
