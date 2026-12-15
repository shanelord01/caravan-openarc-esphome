"""Crash report: why the unit last restarted, and its last crashes, for the Settings page.

Every start is logged in flash with the chip's reason (power on, crash, watchdog, brownout,
software restart and so on), how long the unit had run before it, and for a software restart what
asked for it. Parts of the firmware that restart the unit on purpose say why with note_restart();
any other restart ESPHome makes is put down to the part that was running when it was asked for.
The last 12 starts are kept. The newest one is also logged at start-up and shown by a sensor.

ESPHome records each crash (type, address, backtrace) in memory that survives a restart but not a
power cycle, and shows it only on the USB log at start-up or to an ESPHome API client. When the
owner turns the report on (it starts off), this copies that record to flash at the next start, so
it can be read later on the page, and copied for decoding against the release's ELF file. The
last 3 crashes are kept.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.logger import request_log_listener
from esphome.components.ota import request_ota_state_listeners
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32", "logger", "ota"]

CONF_BOARD = "board"

crash_report_ns = cg.esphome_ns.namespace("crash_report")
CrashReport = crash_report_ns.class_("CrashReport", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(CrashReport),
        # Which board's ELF file the addresses belong to, shown with the report.
        cv.Required(CONF_BOARD): cv.string,
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_board(config[CONF_BOARD]))
    cg.add_define("USE_CRASH_REPORT")
    request_log_listener()
    # A firmware update notes itself as the reason for the restart that follows it.
    request_ota_state_listeners()
    # Keeps ESP-IDF's abort message (a stack overflow names its task) for the next start.
    cg.add_build_flag("-Wl,--wrap=esp_system_abort")
    # Names the task behind a restart made with esp_restart() directly, outside ESPHome.
    cg.add_build_flag("-Wl,--wrap=esp_restart")
