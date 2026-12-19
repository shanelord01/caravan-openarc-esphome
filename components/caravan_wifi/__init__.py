"""Caravan Wi-Fi: room for the networks saved on the unit's page.

The page saves up to three Wi-Fi networks. At start-up, caravan-common.yaml adds them to the
Wi-Fi component's station list, ahead of the network saved during setup, so the list needs four
entries. From ESPHome 2026.12 that list is sized when the firmware is built: a network added
beyond its size is dropped without an error. This asks for the four entries. Older ESPHome sizes
the list at run time (the init_sta call in caravan-common.yaml), so nothing is needed there.
"""
import esphome.config_validation as cv

DEPENDENCIES = ["wifi"]

# The page's three networks, then the setup network.
PAGE_NETWORKS = 3
STATION_SLOTS = PAGE_NETWORKS + 1

CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    try:
        from esphome.components.wifi import request_wifi_network_slots
    except ImportError:  # ESPHome before 2026.12
        return
    request_wifi_network_slots(STATION_SLOTS)
