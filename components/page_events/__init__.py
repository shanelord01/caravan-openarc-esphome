"""Page events: what the live stream (/events) sends to pages and apps.

A page that is still loading does not miss a change.

When a page opens the live stream (/events), web_server sends it every entity in turn, which takes a
few seconds. A change to an entity already sent is dropped for that page while the rest go out, so
the page would show the old state until the entity changed again or the page was reloaded. This keeps
note of what changed meanwhile and sends those states once every page has its full list.

Add `page_events:` next to `web_server:`.

leave_out: switches to keep off the stream. For a setting: apps list every switch the stream sends
that they don't know to be a setting. The page reads one of these by itself, with
GET /switch/<name>. Home Assistant still has it.

What only the admin may see (caravan_auth's admin_only, and the log) goes to an admin's streams only.
A phone paired with Openarc Remote gets the lines of the VPN detailed log too.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import switch
from esphome.const import CONF_ID

DEPENDENCIES = ["web_server", "esp32", "caravan_auth"]

page_events_ns = cg.esphome_ns.namespace("page_events")
PageEvents = page_events_ns.class_("PageEvents", cg.Component)

CONF_LEAVE_OUT = "leave_out"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(PageEvents),
        cv.Optional(CONF_LEAVE_OUT, default=[]): cv.ensure_list(cv.use_id(switch.Switch)),
    }
).extend(cv.COMPONENT_SCHEMA)

# AsyncEventSource::deferrable_send_state(void *, message_generator_t *), which web_server calls for
# every state change. If ESPHome renames it or changes its arguments, the build fails to link.
SEND_STATE = (
    "_ZN7esphome10web_server16AsyncEventSource21deferrable_send_state"
    "EPvPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE"
)
# AsyncEventSourceResponse::deferrable_send_state(void *, bool, message_generator_t *), which it calls
# for each entity in the list a new page gets.
SEND_LISTED = (
    "_ZN7esphome10web_server24AsyncEventSourceResponse21deferrable_send_state"
    "EPvbPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE"
)

# AsyncEventSource::try_send_nodefer(const char *, size_t, const char *, uint32_t, uint32_t), which it
# calls for each log line and ping.
SEND_TEXT = "_ZN7esphome10web_server16AsyncEventSource16try_send_nodeferEPKcjS3_mm"


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    for id_ in config[CONF_LEAVE_OUT]:
        cg.add(var.leave_out(await cg.get_variable(id_)))
    cg.add_build_flag(f"-Wl,--wrap={SEND_STATE}")
    cg.add_build_flag(f"-Wl,--wrap={SEND_LISTED}")
    cg.add_build_flag(f"-Wl,--wrap={SEND_TEXT}")
