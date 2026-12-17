"""Lean update: download a firmware update from a fresh start with Bluetooth off.

A download over https needs a large block of internal RAM. After hours of running, the display
link, the screen and Tailscale leave less of it, and in smaller pieces. When an update from
GitHub is about to start, this restarts the unit first. That start keeps Bluetooth off (the
display link is the largest user of internal RAM), then checks for the update and installs it.
The new firmware then starts normally.

The flag that asks for the lean start lives in memory that survives a restart but not a power
cut, and is cleared as soon as it is read, so the unit can't get stuck in it. If the lean start
can't install the update within its time limit, or the download fails, the unit restarts
normally. Uploads over USB are left alone.

Needs `esp32_ble: enable_on_boot: false`: this turns Bluetooth on at start-up, unless the start
is a lean one.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import esp32_ble
from esphome.components.http_request.ota import OtaHttpRequestComponent
from esphome.components.http_request.update import HttpRequestUpdate
from esphome.components.ota import request_ota_state_listeners
from esphome.const import CONF_ID, CONF_TIMEOUT

DEPENDENCIES = ["esp32", "esp32_ble", "http_request", "ota", "update"]

CONF_BLE_ID = "ble_id"
CONF_OTA_ID = "ota_id"
CONF_UPDATE_ID = "update_id"

lean_update_ns = cg.esphome_ns.namespace("lean_update")
LeanUpdate = lean_update_ns.class_("LeanUpdate", cg.Component)


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(LeanUpdate),
        cv.GenerateID(CONF_BLE_ID): cv.use_id(esp32_ble.ESP32BLE),
        cv.Required(CONF_OTA_ID): cv.use_id(OtaHttpRequestComponent),
        cv.Required(CONF_UPDATE_ID): cv.use_id(HttpRequestUpdate),
        cv.Optional(CONF_TIMEOUT, default="5min"): cv.positive_time_period_milliseconds,
    }
).extend(cv.COMPONENT_SCHEMA)


def _final_validate(config):
    import esphome.final_validate as fv

    full = fv.full_config.get()
    ble = full.get("esp32_ble", {})
    if ble.get("enable_on_boot", True):
        raise cv.Invalid(
            "lean_update turns Bluetooth on at start-up: set esp32_ble: enable_on_boot: false"
        )
    # The update must install through the OTA this watches, or the lean restart never happens.
    for u in full.get("update", []):
        if str(u.get(CONF_ID)) == str(config[CONF_UPDATE_ID]) and str(u.get(CONF_OTA_ID)) != str(config[CONF_OTA_ID]):
            raise cv.Invalid("lean_update: update_id must install through ota_id")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    request_ota_state_listeners()
    cg.add_define("USE_LEAN_UPDATE")
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_ble(await cg.get_variable(config[CONF_BLE_ID])))
    cg.add(var.set_ota(await cg.get_variable(config[CONF_OTA_ID])))
    cg.add(var.set_update(await cg.get_variable(config[CONF_UPDATE_ID])))
    cg.add(var.set_time_limit(config[CONF_TIMEOUT]))
