# Add it to Home Assistant

Home Assistant finds the unit by itself when both are on the same network.

1. Plug the unit in (or restart it). Add it to Home Assistant within an hour of it starting: after an hour, a unit without a Home Assistant key refuses new connections until it is restarted.
2. In Home Assistant, open **Settings**, **Devices & services**. A **Caravan** (ESPHome) device appears under **Discovered**. Click **Add**.
3. If it doesn't appear, click **Add integration**, choose **ESPHome**, and type `openarc.local` (or the unit's address).
4. Home Assistant sets its own key on the unit. From then on, only that Home Assistant can connect.

## What you get

| Entity | What it is |
|---|---|
| Battery State of Charge, Voltage, Current, Power, Temperature | The house battery |
| Load Current | What the van is drawing |
| Mains, Car and Solar Charging; Mains Input Voltage and Current; Solar Voltage, Current and Power | Charging sources |
| Charging Stage, Charger Output Current | The charger |
| Solar Energy Today, Solar Energy Yesterday | Solar energy in Wh. Solar Energy Today works in the Energy dashboard |
| Battery Lowest Yesterday, Battery Highest Yesterday | Yesterday's lowest and highest charge |
| Battery Hourly Log, Battery Daily Lowest Log, Battery Daily Highest Log, Solar Daily Log, Solar Hourly Log | The history the RedVision display keeps, under the device's Diagnostic section (see below) |
| Rogue 1 Tank 1, Rogue 1 Tank 2 and so on | Tank levels in % |
| Rogue 1 Output 1 to Rogue 4 Output 10, All Lights | The outputs you can switch |
| Rogue 1 Output 6 Brightness and so on | The brightness of a light that dims, 1 to 100%. Only the lights marked dimmable on the page get one (see below) |
| Load Power, Load Energy | The whole load in W, and the energy it has used in Wh |
| Rogue 1 Output 1 Energy and so on | The energy each output has used in Wh, from what the unit learned it draws (see below) |
| Mixed Load Power, Mixed Load Energy | The load no switch accounts for: things that are always on, cycle by themselves, or aren't on a Rogue output. A best guess |
| Battery Charge Energy, Battery Discharge Energy | Energy into and out of the battery in Wh, from Battery Power |
| Car Input Power, Car Input Energy | Power and energy in from the car (DC-DC charger) |
| Mains Input Power, Mains Input Energy | Power and energy in from mains. Mains is AC, so volts times amps reads a little over the real power |
| Fault Active, Active Faults | REDARC faults |
| Firmware | Software updates (Home Assistant shows them in Settings too) |
| Last Restart | Why the unit last started, such as Power on, Crash, Brownout or what asked for a software restart, and how long it had run before. Under the device's Diagnostic section |
| Display Connection, Pair Now, Check Now and others | Settings, under the device's Configuration section |

Switches and tanks are named by where they are wired: **Rogue 2 Output 6** is output 6 on the second TVMS Rogue. Only the ones your van uses appear. Home Assistant doesn't get the names from RedVision or your template, so rename each one in Home Assistant (open it, then the gear) to what it is, like **Fridge**. The unit's page shows which is which: in Settings, **Switches**, each switch has a tag like **R2 out 6**, meaning **Rogue 2 Output 6** in Home Assistant.

Not every Rogue or light dims, and the unit can't tell which do, so you mark them yourself: on the page, Settings, **Switches**, tap the sun on each light that dims, then **Save**. The unit restarts, and Home Assistant then has a **Brightness** for each of those lights. Setting it turns a light that is off on at that level. Turning the switch on brings the light back at 100%, as the RedVision display does.

Other entity names match the unit's own settings, not the names you gave switches on the page.

**Switch Names**, **Channel Map** and **Fixed Channels** are turned off in Home Assistant, as they are long text for the page's own use.

## Energy dashboard

The unit learns what each switch draws from the change in the load when the switch turns on or off ([how it works](loads.md)), and adds up the energy each one uses. All the energy sensors are in Wh and count up, which is what the Energy dashboard needs. It learns only while it is connected to the display, so **Stay connected** learns fastest. When more is on than the whole load allows, each switch's share is scaled down to fit.

The unit also adds up the energy into and out of the battery, and in from the car and mains chargers. Like the loads, these are counted only while it is connected to the display, so on **Check periodically** they miss what happens between checks.

In Home Assistant, go to Settings, **Dashboards**, **Energy**, and add:

| Energy dashboard | Sensor |
|---|---|
| Electricity grid, consumed from grid | **Mains Input Energy**, with **Mains Input Power**. Add a second grid for **Car Input Energy** and **Car Input Power** if you want the car shown apart |
| Solar panels | **Solar Energy Today**, with **Solar Power** |
| Home battery storage | **Battery Charge Energy** (into the battery) and **Battery Discharge Energy** (out of it), with **Battery State of Charge** |
| Individual devices | **Load Energy** with **Load Power**, then each **Rogue R Output O Energy** you use and **Mixed Load Energy**, each set as included in **Load Energy** so they show as its parts |

Name each output after its switch, like **Fridge**.

**Learned Loads** and **Relearn Loads** are turned off in Home Assistant. The page uses them: Settings, **Your van**, **Loads** shows how many switches it has learned, hides the split on the home page, and starts the learning again.

## Dashboard example

A simple card for the Home Assistant dashboard:

```yaml
type: entities
title: Caravan
entities:
  - sensor.caravan_battery_state_of_charge
  - sensor.caravan_battery_voltage
  - sensor.caravan_load_current
  - sensor.caravan_rogue_3_tank_1
  - switch.caravan_all_lights
  - switch.caravan_rogue_3_output_6
```

Entity names start with your device's name, so check them in **Settings**, **Entities** if a card shows "Entity not available".

## History from the RedVision display

The RedVision display keeps its own history, and the unit reads it every 15 minutes: the charge for each of the last 24 hours, the lowest and highest charge for each of the last 30 days, and solar for each day and hour. The unit's page shows it on the **History** page (tap the battery).

In Home Assistant the five logs are text, newest first, such as `10,1232,557,...`. The first entry of **Solar Daily Log** is today. The two daily battery logs start with yesterday, and the hourly logs with this hour. Home Assistant's own charts only cover times it was connected, while these logs also cover times it wasn't, so a chart drawn from the logs shows the full month straight away.

Home Assistant's built-in cards can't draw a list like this. The [ApexCharts card](https://github.com/RomRider/apexcharts-card) can: install it from **Settings**, **Marketplace** (search for apexcharts), then add cards like these. Change `sensor.caravan_` to match your device's entities.

```yaml
type: custom:apexcharts-card
header:
  show: true
  title: Battery each day
graph_span: 30d
span:
  end: day
yaxis:
  - min: 0
    max: 100
series:
  - entity: sensor.caravan_battery_daily_lowest_log
    name: Lowest
    unit: "%"
    curve: straight
    data_generator: |
      if (!/^[0-9,]+$/.test(entity.state)) return [];
      const d = new Date(); d.setHours(12, 0, 0, 0);
      return entity.state.split(',').map((x, i) => [d.getTime() - (i + 1) * 86400000, Number(x)]).reverse();
  - entity: sensor.caravan_battery_daily_highest_log
    name: Highest
    unit: "%"
    curve: straight
    data_generator: |
      if (!/^[0-9,]+$/.test(entity.state)) return [];
      const d = new Date(); d.setHours(12, 0, 0, 0);
      return entity.state.split(',').map((x, i) => [d.getTime() - (i + 1) * 86400000, Number(x)]).reverse();
```

```yaml
type: custom:apexcharts-card
header:
  show: true
  title: Solar each day
graph_span: 30d
span:
  end: day
yaxis:
  - min: 0
    decimals: 1
series:
  - entity: sensor.caravan_solar_daily_log
    name: Solar
    type: column
    unit: kWh
    float_precision: 1
    data_generator: |
      if (!/^[0-9,]+$/.test(entity.state)) return [];
      const d = new Date(); d.setHours(12, 0, 0, 0);
      return entity.state.split(',').map((x, i) => [d.getTime() - i * 86400000, Number(x) / 1000]).reverse();
```

For solar by the hour, use `sensor.caravan_solar_hourly_log` with `graph_span: 24h`, no `span`, and in the generator `d.setMinutes(30, 0, 0)` with `i * 3600000` in place of the day sums.

**Solar Energy Yesterday**, **Battery Lowest Yesterday** and **Battery Highest Yesterday** are kept in Home Assistant's long-term statistics, so they also build a daily record over time. Each arrives just after midnight, so Home Assistant files it under the day after the one it describes.

## Home Assistant away from the van

If Home Assistant runs at home and the unit is in the van, Home Assistant needs a network path to the van. See [remote access](remote-access.md): with Tailscale on the caravan router, install the Tailscale add-on in Home Assistant and turn on **Accept routes**, then add the unit by its address, like `192.168.2.124`.

Home Assistant keeps trying to reconnect while the van is out of reach, and catches up when it comes back. Its own history has a gap for that time, but the display's history logs above cover it. The unit doesn't restart when Home Assistant is away.
