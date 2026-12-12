# Add it to Home Assistant

Home Assistant finds the Atom by itself when both are on the same network.

1. Plug the Atom in (or restart it). Add it to Home Assistant within an hour of it starting: after an hour, an Atom without a Home Assistant key refuses new connections until it is restarted.
2. In Home Assistant, open **Settings**, **Devices & services**. A **Caravan** (ESPHome) device appears under **Discovered**. Click **Add**.
3. If it doesn't appear, click **Add integration**, choose **ESPHome**, and type `caravan-atom.local` (or the Atom's address).
4. Home Assistant sets its own key on the Atom. From then on, only that Home Assistant can connect.

## What you get

| Entity | What it is |
|---|---|
| Battery State of Charge, Voltage, Current, Power, Temperature | The house battery |
| Load Current | What the van is drawing |
| Mains, Car and Solar Charging; Mains Input Voltage and Current; Solar Voltage, Current and Power | Charging sources |
| Charging Stage, Charger Output Current | The charger |
| Water Tank 1 to 3, Grey Water Tank | Tank levels in % |
| Ceiling Lights, Bed Lights, Fridge, Inverter, Starlink Power and the other switches | The outputs you can switch |
| Fault Active, Active Faults | REDARC faults |
| Firmware | Software updates (Home Assistant shows them in Settings too) |
| Display Connection, Pair Now, Check Now and others | Settings, under the device's Configuration section |

The names match the Atom's own settings, not the names you gave switches on the page. Rename entities in Home Assistant if you want them to match.

**Switch Names**, **Channel Map** and **Fixed Channels** are turned off in Home Assistant, as they are long text for the page's own use.

## Dashboard example

A simple card for the Home Assistant dashboard:

```yaml
type: entities
title: Caravan
entities:
  - sensor.caravan_battery_state_of_charge
  - sensor.caravan_battery_voltage
  - sensor.caravan_load_current
  - sensor.caravan_water_tank_1
  - sensor.caravan_grey_water_tank
  - switch.caravan_ceiling_lights
  - switch.caravan_fridge
```

Entity names start with your device's name, so check them in **Settings**, **Entities** if a card shows "Entity not available".

## Home Assistant away from the van

If Home Assistant runs at home and the Atom is in the van, Home Assistant needs a network path to the van. See [remote access](remote-access.md): with Tailscale on the caravan router, install the Tailscale add-on in Home Assistant and turn on **Accept routes**, then add the Atom by its address, like `192.168.2.124`.

Home Assistant keeps trying to reconnect while the van is out of reach, and catches up when it comes back. The Atom doesn't restart when Home Assistant is away.
