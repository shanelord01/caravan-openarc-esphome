# Add it to Home Assistant

Home Assistant finds the unit by itself when both are on the same network.

1. On the unit's page, open **Settings**, **Access** and press **Add to Home Assistant** (admin only). The unit restarts and listens for Home Assistant for an hour. Until Home Assistant has set its key, the unit doesn't listen for it at all, so nobody else on the network can claim it.
2. In Home Assistant, open **Settings**, **Devices & services**. A **Caravan** (ESPHome) device appears under **Discovered**. Click **Add**.
3. If it doesn't appear, click **Add integration**, choose **ESPHome**, and type `openarc.local` (or the unit's address).
4. Home Assistant sets its own key on the unit. From then on, only that Home Assistant can connect.

## What you get

| Entity | What it is |
|---|---|
| Battery State of Charge, Voltage, Current, Power, Temperature | The house battery |
| Load Current | What the loads are drawing |
| Battery Time Status, Battery Time Left, Battery Time to Full | How long the battery lasts at current use, or until it is full, in minutes ([how it works](battery-time.md)) |
| Battery Cutoff | The charge the time left counts down to, 0 to 90%. Starts at 20% for lithium and 50% for other types |
| Mains, Car (shown as Vehicle on the page) and Solar Charging; Mains Input Voltage and Current; Solar Voltage, Current and Power | Charging sources |
| Charging Stage, Charger Output Current | The charger |
| Solar Energy Today, Solar Energy Yesterday | Solar energy in Wh. Solar Energy Today works in the Energy dashboard |
| Battery Lowest Yesterday, Battery Highest Yesterday | Yesterday's lowest and highest charge |
| Battery Hourly Log, Battery Daily Lowest Log, Battery Daily Highest Log, Solar Daily Log, Solar Hourly Log | The history the RedVision display keeps, under the device's Diagnostic section (see below) |
| Module 1 Tank 1, Module 1 Tank 2 and so on | Tank levels in % |
| Module 1 Output 1 to Module 4 Output 12, All Lights | The outputs you can switch |
| Module 1 Output 6 Brightness and so on | The brightness of a light that dims, 1 to 100%. Only the lights marked dimmable on the page get one (see below) |
| Load Power, Load Energy | The whole load in W, and the energy it has used in Wh |
| Module 1 Output 1 Energy and so on | The energy each output has used in Wh, from what the unit learned it draws (see below) |
| Mixed Load Power, Mixed Load Energy | The load no switch accounts for: things that are always on, cycle by themselves, or aren't on a switched output. A best guess |
| Battery Charge Energy, Battery Discharge Energy | Energy into and out of the battery in Wh, from Battery Power |
| Car Input Power, Car Input Energy | Power and energy in from the vehicle (DC-DC charger) |
| Mains Input Power, Mains Input Energy | Power and energy in from mains. Mains is AC, so volts times amps reads a little over the real power |
| Fault Active, Active Faults | REDARC faults |
| Firmware | Software updates (Home Assistant shows them in Settings too) |
| Install Updates Automatically | Installs updates overnight, 3 days after a release. Off to start with. It needs the unit's timezone, which the page sets when you open Settings, This unit |
| Last Update | The last update installed, when, and whether the unit went back from it and why |
| Last Restart | Why the unit last started, such as Power on, Crash, Brownout or what asked for a software restart, and how long it had run before. Under the device's Diagnostic section |
| Display Connection, Pair Now, Check Now and others | Settings, under the device's Configuration section |
| Battery Calibrating | On while the battery monitor is relearning the battery, after its type or capacity changes. Battery State of Charge reads unknown until it ends with the next full charge |
| Battery Type, Battery Capacity, Battery Current Limit, Low SOC Alarm, Low Voltage Alarm | The battery settings on the RedVision display. Changing the type or capacity makes the battery recalibrate. Under Configuration |
| System Mode, Vehicle Ignition Input, Vehicle Current Limit, AC Current Limit | The charger settings. Storage mode turns every output off, and Touring doesn't turn them back on. Under Configuration |
| Night Mode, Night Mode Start, Night Mode End | Turns the electrical system fan off between the two times. Under Configuration |
| Storage Profile, Storage AC Limit, Storage Keep On | While on, the AC limit drops to Storage AC Limit and every output not in Storage Keep On goes off. Off puts both back. It doesn't change the system mode, and can't be changed while the display isn't connected or the Master Switch holds an output off. Set the outputs to keep on in the page's Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup), **Storage profile**. Under Configuration |
| Air Conditioner, Aircon Last Sent, Air Conditioner Control | AtomS3R with the Zone RV template only. The aircon as last sent (it can't report back), when the unit last sent to it or why it refused, and the setting that turns aircon control on. Aircon Last Sent is under Diagnostic and Air Conditioner Control under Configuration. See [air conditioner](aircon.md) |
| Level Sensor | Whether a [level sensor](level.md) is set up. The readings are on the unit's page and in the apps only. Under Diagnostic |
| Fitted In | What the unit is fitted in: Caravan, Camper, Motorhome, 4WD or Unit name. It changes the wording on the page, and in Openarc Remote from the version after 1.0.1. Under Configuration |
| Master Power | RedVision's Master Switch: On, Off, or Partly off when the IO modules differ |
| Master Switch (switch) | Turns master power on or off, the same as pressing the display's power button twice. It shows off while any IO module's Master Switch is off. If your router, or the unit itself, is on the Master Switch, turning it off also cuts it off, and someone has to turn it back on at the display |
| Logic Circuits | The circuits RedVision keeps on by itself, which Storage mode turns off, and the Master Switch if they are set up that way, with their state. Under Diagnostic |
| Always On Current | What's drawn apart from the switches: the figure you saved in [Step by step](loads.md#step-by-step-beta) (Beta), or the one the unit works out |
| Always On Items | The names you gave what's always on, such as `Router, Cameras`. Under Diagnostic |
| Other Items | The other things without a switch that you named, with their amps if measured, such as `Roof fan 0.30 A`. Under Diagnostic |
| Module 1 Loads to Module 4 Loads | What each output on that module draws, in amps. Under Diagnostic, see [what each switch draws](#what-each-switch-draws) |
| Relearn Loads | Forgets what each switch draws and starts learning again. Under Configuration |
| Locked Outputs | The outputs the Master Switch is holding off, by address, such as `48.16 48.17`. Under Diagnostic |

**Logic Circuits**, **Locked Outputs**, **Show Load Split** and **Relearn Loads** are on by default from version 1.09.11. If Openarc was already in Home Assistant, enable them once yourself in the device's list of entities.

Switches and tanks are named by where they are wired: **Module 2 Output 6** is output 6 on the second IO module the unit found, which can be a TVMS Rogue or a TVMS1280. Only the ones in use appear. Home Assistant doesn't get the names from RedVision or your template, so rename each one in Home Assistant (open it, then the gear) to what it is, like **Fridge**. The unit's page shows which is which: in Settings, **Your van**, **Switches and template**, each switch has a tag like **Rogue 2 out 6**, showing the module's type and where it is wired. The tag's tooltip gives its name in Home Assistant, like **Module 2 Output 6**.

Units updated from version 1.06 or earlier renamed these entities from **Rogue 2 Output 6** to **Module 2 Output 6**, keeping the same numbers. Home Assistant lists them as new entities, so point automations, dashboards and the Energy dashboard at the new ones, then delete the old ones that show as unavailable.

Not every light dims, and TVMS1280 outputs don't dim at all, and the unit can't tell which do, so you mark them yourself: on the page, Settings, **Your van**, **Switches and template**, tap the sun on each light that dims, then **Save**. The unit restarts, and Home Assistant then has a **Brightness** for each of those lights. Setting it turns a light that is off on at that level. Turning the switch on brings the light back at 100%, as the RedVision display does.

The system doesn't report the vehicle and AC current limits or night mode, so those read unknown until set once from the unit, then show the last value the system accepted. A change made on the RedVision display doesn't reach them.

Other entity names match the unit's own settings, not the names you gave switches on the page.

**Switch Names**, **Channel Map** and **Fixed Channels** are turned off in Home Assistant, as they are long text for the page's own use.

## How often readings update

With **Display Connection** on **Always on**, readings are live. On **Connect when in use**, they are live while the unit's page or Openarc Remote is open. The rest of the time the unit checks the display every 5 minutes, for about 10 seconds. Change the wait with **Check Every**, 2 to 60 minutes. Switches in Home Assistant only work while the unit is connected.

## Energy dashboard

The unit learns what each switch draws from the change in the load when the switch turns on or off ([how it works](loads.md)), and adds up the energy each one uses. All the energy sensors are in Wh and count up, which is what the Energy dashboard needs. It learns only while it is connected to the display, so **Always on** learns fastest. When more is on than the whole load allows, each switch's share is scaled down to fit.

The unit also adds up the energy into and out of the battery, and in from the vehicle and mains chargers. Like the loads, these are counted only while it is connected to the display, so on **Connect when in use** they miss what happens between checks.

In Home Assistant, go to Settings, **Dashboards**, **Energy**, and add:

| Energy dashboard | Sensor |
|---|---|
| Electricity grid, consumed from grid | **Mains Input Energy**, with **Mains Input Power**. Add a second grid for **Car Input Energy** and **Car Input Power** if you want the vehicle shown apart |
| Solar panels | **Solar Energy Today**, with **Solar Power** |
| Home battery storage | **Battery Charge Energy** (into the battery) and **Battery Discharge Energy** (out of it), with **Battery State of Charge** |
| Individual devices | **Load Energy** with **Load Power**, then each **Module M Output O Energy** you use and **Mixed Load Energy**, each set as included in **Load Energy** so they show as its parts |

Name each output after its switch, like **Fridge**.

## What each switch draws

**Module 3 Loads** reads like `1=1.80, 6=4.00m, 8=4.60/2.60m`: output 1 draws 1.80 A, output 6 draws 4.00 A, and output 8 draws 4.60 A when it turns on and 2.60 A once it has been on for 10 minutes. A water pump measured in Step by step reads like `3=0.55-5.20m`: 0.55 A with the taps closed, and 5.20 A with one open. `m` means you measured a figure in Step by step. Outputs it hasn't learned are left out.

To get one switch as its own sensor, go to Settings, **Devices & services**, **Helpers**, add a **Template** sensor with the unit A, and use this with your own entity and output number:

```jinja
{% set found = states('sensor.caravan_module_3_loads') | regex_findall('(?:^|, )8=([0-9.]+)') %}
{{ found[0] if found else none }}
```

Home Assistant takes 255 characters in one reading. If your item names don't fit, the last ones are counted, such as `3 more`.

**Learned Loads** and **Load Split** are turned off in Home Assistant, as they are for the page and apps: Settings, **Your van**, **Loads** shows how many switches it has learned, hides the split on the home page, and starts the learning again.

## Dashboard example

A simple card for the Home Assistant dashboard:

```yaml
type: entities
title: Caravan
entities:
  - sensor.caravan_battery_state_of_charge
  - sensor.caravan_battery_voltage
  - sensor.caravan_load_current
  - sensor.caravan_module_3_tank_1
  - switch.caravan_all_lights
  - switch.caravan_module_3_output_6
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

## Home Assistant somewhere else

If Home Assistant runs at home and the unit is somewhere else, Home Assistant needs a network path to it. See [remote access](remote-access.md): with Tailscale on the router the unit uses, install the Tailscale add-on in Home Assistant and turn on **Accept routes**, then add the unit by its address, like `192.168.2.124`.

Home Assistant keeps trying to reconnect while the unit is out of reach, and catches up when it comes back. Its own history has a gap for that time, but the display's history logs above cover it. The unit doesn't restart when Home Assistant is away.
