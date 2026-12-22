"""Page events: a page that is still loading does not miss a change.

When a page opens the live stream (/events), web_server sends it every entity in turn, which takes a
few seconds. A change to an entity already sent is dropped for that page while the rest go out, so
the page would show the old state until the entity changed again or the page was reloaded. This keeps
note of what changed meanwhile and sends those states once every page has its full list.

No options: add `page_events:` next to `web_server:`.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["web_server", "esp32"]

page_events_ns = cg.esphome_ns.namespace("page_events")
PageEvents = page_events_ns.class_("PageEvents", cg.Component)

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(PageEvents)}).extend(cv.COMPONENT_SCHEMA)

# AsyncEventSource::deferrable_send_state(void *, message_generator_t *), which web_server calls for
# every state change. If ESPHome renames it or changes its arguments, the build fails to link.
SEND_STATE = (
    "_ZN7esphome10web_server16AsyncEventSource21deferrable_send_state"
    "EPvPFvPNS0_9WebServerES2_RNS_4json11JsonBuilderEE"
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add_build_flag(f"-Wl,--wrap={SEND_STATE}")
