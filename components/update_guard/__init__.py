"""Update guard: goes back to the version before when an update turns out bad.

The bootloader already goes back by itself when new firmware stops in its first minute. This
watches the first 24 hours of running time after that. The unit goes back if the new version:

  - crashes three times (switching the power off and on doesn't count)
  - can't join the Wi-Fi the update came over, although that network is in range
  - can't connect to its display, although the display answers and it worked before the update
  - can't restore remote access that worked just before the update, on the same network and with
    the internet working

Each of the last three stops being watched as soon as it has worked once on the new version. A
router that is off, a display that is off or in use by the phone app, a new place or no internet
never count.

If Step by step (redarc_rbus) is running, it waits until the run has ended and put back what it turned
off, as the version before may not know how. That gets 10 minutes at most, from each start. After three crashes it also
gets no more than one crash or a few restarts.

It goes back once: the record of it stays in flash, a version gone back from isn't watched again
if the owner installs it again, and nothing here installs anything. Settings are not touched. It
stays on the new version if the one before can't read the settings saved now (before Openarc 1.09)
or has been written over since.

Each image carries its board and version where the signature covers them (image_tag.h). With signed
updates on, a download that isn't the version offered, for this board, is refused before it starts.

Firmware put on over USB is not watched.

With "automatic", it also installs updates by itself while that setting is on: between 2 and 5 am,
3 days after the unit first saw the release, when nobody has opened the page or changed anything for
15 minutes. Only a newer release, never one it went back from, and never while the last one is still
being watched. It checks again first, so a release that was pulled is not installed. A download that
fails is tried again the next night, three nights in all.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
import esphome.final_validate as fv
from esphome.components import redarc_rbus, text_sensor, time as time_, update
from esphome.components.redarc_rbus.sensor import LoadSplit
from esphome.components.ota import OTAComponent, request_ota_state_listeners
from esphome.const import CONF_ID, CONF_TIME_ID, ENTITY_CATEGORY_DIAGNOSTIC

DEPENDENCIES = ["esp32", "ota", "update", "wifi", "caravan_auth"]
AUTO_LOAD = ["watchdog", "text_sensor"]

CONF_OTA_ID = "ota_id"
CONF_UPDATE_ID = "update_id"
CONF_REDARC_RBUS_ID = "redarc_rbus_id"
CONF_LOADS_ID = "loads_id"
CONF_TAILSCALE = "tailscale"
CONF_TAILCAT = "tailcat"
CONF_ENABLED = "enabled"
CONF_CONNECTED = "connected"
CONF_BOARD = "board"
CONF_LAST_UPDATE = "last_update"
CONF_AUTOMATIC = "automatic"
CONF_TIMEZONE_KNOWN = "timezone_known"

update_guard_ns = cg.esphome_ns.namespace("update_guard")
UpdateGuard = update_guard_ns.class_("UpdateGuard", cg.PollingComponent)

# Lambdas: whether it is switched on and set up, and whether it is connected.
REMOTE_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_ENABLED): cv.returning_lambda,
        cv.Required(CONF_CONNECTED): cv.returning_lambda,
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(UpdateGuard),
        # Built into the image, which is refused on any other board.
        cv.Required(CONF_BOARD): cv.All(cv.string_strict, cv.Length(min=1, max=23)),
        cv.Required(CONF_OTA_ID): cv.use_id(OTAComponent),
        cv.Required(CONF_UPDATE_ID): cv.use_id(update.UpdateEntity),
        cv.Required(CONF_REDARC_RBUS_ID): cv.use_id(redarc_rbus.RedarcRbus),
        cv.Required(CONF_LOADS_ID): cv.use_id(LoadSplit),
        cv.Optional(CONF_TAILSCALE): REMOTE_SCHEMA,
        cv.Optional(CONF_TAILCAT): REMOTE_SCHEMA,
        cv.Optional(CONF_LAST_UPDATE): text_sensor.text_sensor_schema(
            icon="mdi:update", entity_category=ENTITY_CATEGORY_DIAGNOSTIC
        ),
        cv.Optional(CONF_AUTOMATIC): cv.Schema(
            {
                cv.Required(CONF_TIME_ID): cv.use_id(time_.RealTimeClock),
                cv.Required(CONF_ENABLED): cv.returning_lambda,
                cv.Required(CONF_TIMEZONE_KNOWN): cv.returning_lambda,
            }
        ),
    }
).extend(cv.polling_component_schema("10s"))


def _final_validate(config):
    version = fv.full_config.get()["esphome"].get("project", {}).get("version", "")
    if not 1 <= len(version) <= 15:
        raise cv.Invalid(f"The project version is built into the image and can have 1 to 15 characters: {version!r}")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


async def to_code(config):
    request_ota_state_listeners()
    cg.add_define("UPDATE_GUARD_BOARD", config[CONF_BOARD])
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_ota(await cg.get_variable(config[CONF_OTA_ID])))
    cg.add(var.set_update(await cg.get_variable(config[CONF_UPDATE_ID])))
    cg.add(var.set_hub(await cg.get_variable(config[CONF_REDARC_RBUS_ID])))
    cg.add(var.set_loads(await cg.get_variable(config[CONF_LOADS_ID])))
    for key, setter in ((CONF_TAILSCALE, var.set_tailscale), (CONF_TAILCAT, var.set_tailcat)):
        if remote := config.get(key):
            on = await cg.process_lambda(remote[CONF_ENABLED], [], return_type=cg.bool_)
            ok = await cg.process_lambda(remote[CONF_CONNECTED], [], return_type=cg.bool_)
            cg.add(setter(on, ok))
    if last := config.get(CONF_LAST_UPDATE):
        cg.add(var.set_last_update(await text_sensor.new_text_sensor(last)))
    if auto := config.get(CONF_AUTOMATIC):
        clock = await cg.get_variable(auto[CONF_TIME_ID])
        on = await cg.process_lambda(auto[CONF_ENABLED], [], return_type=cg.bool_)
        known = await cg.process_lambda(auto[CONF_TIMEZONE_KNOWN], [], return_type=cg.bool_)
        cg.add(var.set_automatic(clock, on, known))
