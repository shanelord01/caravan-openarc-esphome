"""Crash report: keeps the last crash in flash, for the Settings page.

ESPHome records each crash (type, address, backtrace) in memory that survives a restart but not a
power cycle, and shows it only on the USB log at start-up or to an ESPHome API client. When the
owner turns the report on (it starts off), this copies that record to flash at the next start, so
it can be read later on the page, and copied for decoding against the release's ELF file.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components.logger import request_log_listener
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32", "logger"]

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
