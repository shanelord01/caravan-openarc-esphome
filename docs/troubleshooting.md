# Troubleshooting

## The page won't open

- **Use http.** Type `http://`, not `https://`. Many browsers add `https://` by themselves. The unit has no security certificate, so `https://` addresses fail straight away. Type the address in full: `http://openarc.local`.
- **Name doesn't open.** If `openarc.local` fails, your phone may not support `.local` names. Some phones (mostly Android) don't support `.local` names. Find **openarc** in your router's list of connected devices and use its number address, like `http://192.168.2.124`.
- **Older software.** Units on older software use the name `caravan-atom.local` and the **Caravan Atom Setup** hotspot. After the update they use `openarc.local` and **Openarc Setup**. Update your bookmark or home screen icon.
- **Phone not on the same Wi-Fi as the unit.** From anywhere else you need [remote access](remote-access.md).
- **Not on Wi-Fi.** If it can't find a network it knows, it starts the **Openarc Setup** hotspot. Join it, sign in with the admin password if it asks, and choose the Wi-Fi again. See [install](install.md#set-up-wi-fi-with-the-hotspot).

## It won't join a new network

The hotspot only opens when none of the saved networks can be reached. If one still can, the unit stays on it. This happens when it is parked in range of a network it already knows, such as your home Wi-Fi. Holding the unit's button clears the page's passwords, not the Wi-Fi.

If the unit is still on a network you can reach, open the page and add the new network in Settings, **Connection**, **Wi-Fi networks**.

Otherwise, set it over USB:

1. Plug the unit into a computer with a USB data cable.
2. In Chrome or Edge on that computer, go to `https://web.esphome.io`. Safari and Firefox can't reach USB devices.
3. Click **Connect** and pick the unit's port.
4. Choose **Configure Wi-Fi**, pick the network and type its password.

The unit joins it straight away. After a restart it prefers networks saved on the page, so remove the old one there if it's still in range.

## It says "Not connected" or switches don't work

The unit talks to the RedVision display over Bluetooth, and the display can only talk to one device at a time.

- **The RedVision phone app is open.** Close it. The unit then connects by itself, unless its connection is set to **Off (phone app)** (Settings, **Display**, **Bluetooth**).
- **Tap Connect now** on the home page to connect straight away.
- **The RedVision app can't connect.** Close the unit's page and Openarc Remote on every device, including a wall tablet, and wait 2 minutes. On **Always on** the RedVision app can't connect at all.
- **Too far away.** Move the unit closer to the display, with less metal in between. In Home Assistant, **BLE Signal** shows the strength: around -70 dBm or better is good.
- **Needs pairing again.** If the page asks for pairing, open Settings, **Display**, **Pairing**, and follow the steps there, or use **Run setup again**.

## A switch does nothing

A padlock and **Locked by Master Switch** mean RedVision's Master Switch is holding the switch off. Turn master power back on at the display: press its power button twice. An admin can also do it on the unit's page, once master power is shown there: Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup), **Master power**. So can Home Assistant, and a phone the admin has allowed, in the app (Beta): Settings, **Connection**, **Openarc Remote**, **Allow master power**. **If your router, or the unit itself, is on the Master Switch, turning master power off also cuts it off. You can't turn it back on from away: someone has to do it at the display.** The small shield is something else. It marks a switch that asks before turning off, such as the fridge.

Some circuits are held on (or off) by your RedVision setup, for example an entrance light that is always powered. The unit can't override that, so it leaves them out.

Some switches are not always fitted, like the fresh water pump. They are marked **Option** and hidden by default. Show them in Settings, **Your van**, **Switches and template** if you have one.

## A switch has the wrong name

Names come from your RedVision setup, or from the template you chose. Rename any switch in Settings, **Your van**, **Switches and template**. To read the names from RedVision again, tap **Read names from RedVision** on that page.

## A switch or tank is missing

The unit finds them by reading RedVision. It counts an output as a switch when RedVision gives it a name of its own, so an output still called something like "Dimmable Output 7" is left out. Give it a name in RedVision, then tap **Read names from RedVision** in Settings, **Your van**, **Switches and template**. The unit saves what it finds and restarts, and the switch appears a minute later.

Read the names with master power on and the system in Touring mode. While the Master Switch or Storage mode holds outputs off, the unit can't tell a new switch from a circuit RedVision keeps on by itself, so it leaves the new one out. On first setup it adds them all instead, so if outputs were held off then, read the names again.

Some systems lock one light while another is on, such as amber and white awning lights. If one is missing, turn both off, then read the names again.

## All Lights does nothing

All Lights switches the lights in its group, which your template fills in. To change the group, go to Settings, **Your van**, **Switches and template**, tap the group icon on each light you want in it, and tap **Save**. All Lights is hidden while the group is empty. You can also choose a template again, or **No template**, which picks the inside lights by their names. If a template doesn't work as it should, tap **Put it back** on the note it shows, or choose the one you had before.

## Forgot the admin password

See [Access, passwords and kiosks](sign-in.md).

## Home Assistant can't connect

A unit that hasn't been added to Home Assistant accepts it only during the first hour after it starts. Unplug the unit for a few seconds, plug it back in, and add it again. See [Home Assistant](home-assistant.md).

## The unit keeps restarting

Settings, **This unit**, **Diagnostics** lists the unit's last 12 starts, newest first, each with when it started, why, how long it had run before, and how much memory was free just before. Home Assistant's **Last Restart** sensor shows the newest one.

| Reason | What it means |
|---|---|
| Power on | The power was off, or the unit was plugged in |
| Software restart | The unit restarted itself on purpose. The reason after it says what asked: a firmware update, the Restart button, saving Wi-Fi networks, a new switch layout from the display, Tailscale not reconnecting, another part of the software by name, or the task that restarted the chip directly |
| Crash | The software stopped with an error. It shows the message the software stopped with, such as a stack overflow and the task it was in |
| Task watchdog, Interrupt watchdog | The software stalled or froze and the chip restarted it. A task watchdog names the tasks that stalled |
| Brownout | The supply voltage dropped too low |

To keep the details of a crash, turn on the **Crash report** in Settings, **This unit**, **Diagnostics**. The unit then keeps its last 3 crashes, each with where in the software it stopped, even after a power cut. They show at the top of the page. Tap **Copy** to copy the diagnostics together, and paste them into a new issue on the project's GitHub page. **Clear** removes them once they have been sent. The crash report is off until you turn it on. The list of restarts is always kept.

On a board with Tailscale, the page also has the **VPN detailed log**. It writes each step of remote access (Tailcat, relays and the tunnel) to the unit's log, for when the phone app or Tailscale can't reach the unit. Read it in **View logs**, and turn it off when you're done. It is off until you turn it on.

Under Diagnostic on the unit's device page, Home Assistant shows **Free Memory**, **Lowest Free Memory** and **Web Connections** (open connections to the page; one browser often holds two or three).

To read the addresses yourself, download the `.elf` file for your board and version from the release, then run `addr2line -pfiaC -e caravan-<board>-<version>.elf` followed by the addresses on the report's "Use:" line. Use the `addr2line` from the ESP32-S3 toolchain that comes with ESP-IDF.

## Remote access says "Paused"

If the unit crashes 3 times in a row within a few minutes of Tailscale starting, it holds Tailscale back, so a crash that comes with it can't keep restarting the unit. Settings, **Connection**, then shows "Paused". It starts Tailscale again by itself once the unit has run 10 minutes without a crash. Tap **Reconnect remote access** at the top of that page to start it sooner. Check Settings, **This unit**, **Diagnostics** for what crashed, and report it if it happens again.

## The aircon misses commands

The AtomS3R's infrared light reaches only a short way, less far than the aircon's handheld remote. Put the unit right under the aircon, its top edge pointing at it. See [air conditioner](aircon.md).

## Update failed

The unit keeps running its old version if an update doesn't finish. For the first day after an update, the unit goes back to the version it had if the new one keeps crashing, or can't get back on your Wi-Fi, to your display or to remote access that worked before. A router or display that is off doesn't count. Settings, **This unit** says what happened. Unless the power was cut in its first minute, a version it went back from doesn't install automatically again. You can still tap **Install update**. Check the unit has internet, then try again from Settings, **This unit**, Software. You can always reinstall over USB from the [web installer](https://shanelord01.github.io/caravan-openarc-esphome/). Choose **Install** (not erase) to keep your settings.

From version 1.08.00, the unit restarts first and installs the update with Bluetooth off, which leaves the most memory for the download. The page and the display link drop for about a minute, and the AtomS3R's screen shows **UPDATING**. If that start can't install the update, the unit restarts normally on the version it had.

On version 1.07.00, a Freenove or AtomS3R can run short of memory for the download, so the update fails or the unit doesn't see the new version. Unplug the unit's power for a few seconds, then install the update as soon as the page is back. If it still fails, reinstall over USB from the web installer with **Install**. Version 1.07.01 and later fix this.

## Start again from scratch

On the [web installer](https://shanelord01.github.io/caravan-openarc-esphome/), install with **Erase device** ticked. This clears everything, including Wi-Fi, pairing and the password.
