"""Sign-in for the caravan web page: admin password with backup codes, optional access password,
guest access (control, view only or off) and kiosks.

Replaces the browser's password popup (web_server auth). Leave web_server's own auth out.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import web_server_base
from esphome.const import CONF_ID
from esphome.core import CORE

DEPENDENCIES = ["web_server_base", "esp32"]
AUTO_LOAD = ["sha256"]

CONF_ADMIN_ONLY = "admin_only"
CONF_INITIAL_PASSWORD = "initial_password"

caravan_auth_ns = cg.esphome_ns.namespace("caravan_auth")
CaravanAuth = caravan_auth_ns.class_("CaravanAuth", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(CaravanAuth),
        cv.GenerateID(web_server_base.CONF_WEB_SERVER_BASE_ID): cv.use_id(web_server_base.WebServerBase),
        # Used only until an admin password is set on the page. Without it the page is open until the
        # owner sets one (the setup wizard asks).
        cv.Optional(CONF_INITIAL_PASSWORD): cv.string,
        # Texts and text sensors only the admin can read over the web. page_events keeps them, and
        # the log, off the live stream of anyone else.
        cv.Optional(CONF_ADMIN_ONLY, default=[]): cv.ensure_list(cv.use_id(cg.EntityBase)),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    base = await cg.get_variable(config[web_server_base.CONF_WEB_SERVER_BASE_ID])
    var = cg.new_Pvariable(config[CONF_ID], base)
    await cg.register_component(var, config)
    # Web server settings and its connection count: see __wrap_httpd_start in caravan_auth.cpp.
    cg.add_build_flag("-Wl,--wrap=httpd_start")
    cg.add_build_flag("-Wl,--wrap=httpd_stop")
    for id_ in config[CONF_ADMIN_ONLY]:
        cg.add(var.add_admin_only(await cg.get_variable(id_)))
    if CONF_INITIAL_PASSWORD in config:
        cg.add(var.set_initial_password(config[CONF_INITIAL_PASSWORD]))
    # Phone pairing for Openarc Remote, on boards whose Tailscale component runs Tailcat.
    ts_conf = CORE.config.get("tailscale")
    if isinstance(ts_conf, dict) and "tailcat" in ts_conf:
        ts = await cg.get_variable(ts_conf[CONF_ID])
        cg.add(var.set_tailscale(ts))
        cg.add_define("USE_CARAVAN_PAIRING")
        # The QR code library ESPHome's qr_code component uses, so a board with the screen links one copy.
        cg.add_library("wjtje/qr-code-generator-library", "1.7.0")
