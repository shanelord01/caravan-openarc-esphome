# Troubleshooting

## The page won't open

- **Use http.** Type `http://`, not `https://`. Many browsers add `https://` by themselves. The Atom has no security certificate, so `https://` addresses fail straight away. Type the address in full: `http://caravan-atom.local`.
- **Name doesn't open.** If `caravan-atom.local` fails, your phone may not support `.local` names. Some phones (mostly Android) don't support `.local` names. Find **caravan-atom** in your router's list of connected devices and use its number address, like `http://192.168.2.124`.
- **Phone not on the caravan Wi-Fi.** Away from the van you need [remote access](remote-access.md).
- **Atom not on Wi-Fi.** If it can't find a network it knows, it starts the **Caravan Atom Setup** hotspot. Join it, sign in with the admin password if it asks, and choose the Wi-Fi again. See [install](install.md#set-up-wi-fi-with-the-hotspot).

## It says "Not connected" or switches don't work

The Atom talks to the RedVision display over Bluetooth, and the display can only talk to one device at a time.

- **The RedVision phone app is open.** Close it. With **Check periodically** (Settings, Connection), the Atom steps aside while the app is in use and comes back after.
- **Tap Connect now** on the home page to connect straight away.
- **Too far away.** Move the Atom closer to the display, with less metal in between. In Home Assistant, **BLE Signal** shows the strength: around -70 dBm or better is good.
- **Needs pairing again.** If the page asks for pairing, open Settings and follow the pairing steps there, or use **Run setup again**.

## A switch does nothing

Some circuits are held on (or off) by your RedVision setup, for example an entrance light that is always powered. The Atom can't override that, so it leaves them out.

Some switches are only fitted to some vans, like the fresh water pump. They are marked **Option** and hidden by default. Show them in Settings, Switches if your van has one.

## A switch has the wrong name

Names come from your RedVision setup, or from the template you chose. Rename any switch in Settings, **Switches**. To read the names from RedVision again, tap **Read names from RedVision** on that page.

## A switch or tank is missing

The Atom finds them by reading RedVision. It counts an output as a switch when RedVision gives it a name of its own, so an output still called something like "Dimmable Output 7" is left out. Give it a name in RedVision, then tap **Read names from RedVision** in Settings, **Switches**. The Atom saves what it finds and restarts, and the switch appears a minute later.

## All Lights does nothing

All Lights switches the lights your template lists. Choose a template in Settings, **Switches and template**, or choose **No template**, which picks the inside lights by their names. If a template doesn't work as it should, tap **Put it back** on the note it shows, or choose the one you had before.

## Forgot the admin password

See [Access, passwords and kiosks](sign-in.md).

## Home Assistant can't connect

An Atom that hasn't been added to Home Assistant accepts it only during the first hour after it starts. Unplug the Atom for a few seconds, plug it back in, and add it again. See [Home Assistant](home-assistant.md).

## Update failed

The Atom keeps running its old version if an update doesn't finish. Check the van has internet, then try again from Settings, Software. You can always reinstall over USB from the [web installer](https://shanelord01.github.io/caravan-redvision-esphome/). Choose **Install** (not erase) to keep your settings.

## Start again from scratch

On the [web installer](https://shanelord01.github.io/caravan-redvision-esphome/), install with **Erase device** ticked. This clears everything, including Wi-Fi, pairing and the password.
