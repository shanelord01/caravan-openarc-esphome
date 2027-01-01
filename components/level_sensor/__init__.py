"""Level sensor: reads a SavvyLevel (Savvy4) over Bluetooth and says how the van is sitting, and by how much.

The unit connects only while a Level screen is open on the page or in an app, as the sensor takes one
connection at a time, and lets go after 10 minutes without the van moving. Nothing is written to the
sensor but the standard request for its readings. The sizes and the saved hitch height are kept here.

The page and the apps read GET /auth/level and change things with POST /auth/level (caravan_auth).
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import ble_client, esp32_ble_tracker, select, text_sensor, time
from esphome.const import CONF_ID, CONF_STATUS, CONF_TIME_ID, ENTITY_CATEGORY_DIAGNOSTIC

AUTO_LOAD = ["text_sensor"]
DEPENDENCIES = ["ble_client", "esp32_ble_tracker"]

CONF_DISPLAY_ID = "display_id"
CONF_FITTED_IN_ID = "fitted_in_id"

ns = cg.esphome_ns.namespace("level_sensor")
LevelSensor = ns.class_(
    "LevelSensor", cg.Component, ble_client.BLEClientNode, esp32_ble_tracker.ESPBTDeviceListener
)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(LevelSensor),
            cv.Required(CONF_TIME_ID): cv.use_id(time.RealTimeClock),
            # The display's client, which goes first when both have to connect.
            cv.Required(CONF_DISPLAY_ID): cv.use_id(ble_client.BLEClient),
            cv.Required(CONF_FITTED_IN_ID): cv.use_id(select.Select),
            # "Set up" or "Not set up". The apps show Level only when it is set up.
            cv.Required(CONF_STATUS): text_sensor.text_sensor_schema(
                icon="mdi:spirit-level", entity_category=ENTITY_CATEGORY_DIAGNOSTIC
            ),
        }
    )
    .extend(ble_client.BLE_CLIENT_SCHEMA)
    .extend(esp32_ble_tracker.ESP_BLE_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await ble_client.register_ble_node(var, config)
    await esp32_ble_tracker.register_ble_device(var, config)
    cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))
    cg.add(var.set_display(await cg.get_variable(config[CONF_DISPLAY_ID])))
    cg.add(var.set_fitted_in(await cg.get_variable(config[CONF_FITTED_IN_ID])))
    cg.add(var.set_status(await text_sensor.new_text_sensor(config[CONF_STATUS])))
