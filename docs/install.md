# Install and set up

This takes about 15 minutes. You need the board (an Atom or a Freenove board), a USB-C cable that carries data (some cheap cables only carry power), and a computer with Chrome or Edge.

Want to see it first? The **[demo](https://shanelord01.github.io/caravan-openarc-esphome/demo/)** runs the full page with a sample caravan in your browser. Switch things, look back over a month of history, change colours and run the setup. Nothing is connected to a real system.

## Which board to buy

| | AtomS3 Lite | AtomS3R | Freenove ESP32-S3-WROOM (N8R8) |
|---|---|---|---|
| Price | Cheaper | A little more | About the same as the AtomS3R |
| Size | Tiny, in its own case | Tiny, in its own case | A bare board: needs a case |
| Page, switches, Home Assistant | Yes | Yes | Yes |
| Remote access through your router's Tailscale or Home Assistant | Yes | Yes | Yes |
| Runs Tailscale by itself | No (not enough memory) | Yes | Yes |
| Openarc Remote app, from anywhere with no Tailscale account ([optional paid app](https://openarc.au), on the [App Store](https://apps.apple.com/app/id6848922802) and [Google Play](https://play.google.com/store/apps/details?id=app.openarc.remote)) | No (not enough memory) | Yes | Yes |
| Screen | No | Yes, see [the screen](screen.md) | No |
| Air conditioner by infrared (Zone RV) | No | Yes, from right under the aircon | No |

If your router already runs Tailscale (for example a Teltonika RUTX50), or you use Home Assistant, the **AtomS3 Lite** does everything you need. Buy the **AtomS3R** or a **Freenove** board if you want the unit to join Tailscale by itself, or to use the Openarc Remote app. See [remote access](remote-access.md). Buy the Freenove board with 8 MB flash and 8 MB PSRAM (sold as N8R8).

> The AtomS3R build runs in a Zone RV van, with Tailscale and Openarc Remote. The AtomS3 Lite build has run in the same van. The Freenove build has been tested with a RedVision display, Tailscale and Openarc Remote.

## Install the software

1. On a computer, open the **[web installer](https://shanelord01.github.io/caravan-openarc-esphome/)** in Chrome or Edge.
2. Choose your board: **AtomS3 Lite**, **AtomS3R** or **Freenove ESP32-S3**.
3. Plug the board into the computer. On a Freenove board, use the USB port marked **USB-UART**.
4. Click **Install**, pick the port that appears (on an Atom it often mentions "USB JTAG", on a Freenove board "USB Single Serial"), and confirm. Tick **Erase device** if asked.
5. When it finishes, the installer offers to set up Wi-Fi. Pick the Wi-Fi the unit will use and type its password.

Unplug the unit and put it near your RedVision display.

> If you set up Wi-Fi at home, it will join your home Wi-Fi. You can add the Wi-Fi it will use from then on as a second network later, on the page under Settings, **Connection**, **Wi-Fi networks**.

## Set up Wi-Fi with the hotspot

If the unit can't find a Wi-Fi network it knows, it starts its own hotspot about a minute after power-on:

1. On your phone, join the Wi-Fi network **Openarc Setup** (no password).
2. A page opens by itself (if it doesn't, open `http://192.168.4.1`).
3. Choose the Wi-Fi the unit will use, type its password and save.
4. The unit joins that network, and the hotspot goes away. Your phone goes back to its normal Wi-Fi.

On a new unit the hotspot runs during the first hour after power-on. If you miss it, unplug the unit for a few seconds and plug it back in. Once the unit has joined a network, the hotspot comes back whenever none of its networks can be reached, and from then on it asks for the admin password before you can change the Wi-Fi.

## Where to put it

Plug the unit into USB power within a few metres of the RedVision display, with as little metal as possible between them. Behind the display, in a cupboard next to it or near the Manager unit all work. It needs Bluetooth range to the display and Wi-Fi range to the router.

## Set it up

On your phone, joined to the same Wi-Fi, open:

**http://openarc.local**

Type the `http://` part. The unit has no security certificate, so an address starting with `https://` will not open. If `openarc.local` doesn't open (some Android phones don't support `.local` names), find **openarc** in your router's list of connected devices and open its address, for example `http://192.168.2.124`.

A short setup opens by itself:

<p align="center"><img src="images/wizard.png" width="260" alt="The setup steps"></p>

1. **Welcome.** Name it, and choose what it is fitted in: Caravan, Camper, Motorhome, 4WD or Unit name. The page uses that word. Unit name uses general wording, such as Your setup, and the unit's name in a few places. Openarc Remote follows it from the version after 1.0.1. You can change it later at the top of Settings, **Your van** (or Your camper, Your motorhome, Your 4WD or Your setup).
2. **Find your display.** On the RedVision display, open **Settings**, **Bluetooth**, and get ready to read the 6-digit code. Close the RedVision app on nearby phones and tablets. The unit looks for RedVision displays nearby. Tap yours.
3. **Pair.** Keep the display on **Settings**, **Bluetooth**. Tap **Pair now** on your phone. A 6-digit code appears on the display: type it in, and it sends on the sixth digit.
4. **Your switches.** The unit reads your switches, tanks and their names from RedVision. Then pick your template if there is one (the page marks the one that matches), or choose **No template** to use the RedVision names as they are. The page then asks whether it is working as intended, and **Put it back** undoes it. You can change it later in Settings, **Your van**, **Switches and template**. Circuits that RedVision keeps on all the time (like an entrance light that is always powered) are left out, as the unit can't switch them.
5. **Connection.** Choose **Always on** for a kiosk tablet, or for Home Assistant and dashboard data 24/7. The RedVision app can't connect while this is on. Choose **Connect when in use** if you still use the RedVision app sometimes. The unit connects whenever its page or Openarc Remote is open, and lets go about 2 minutes after you close them. It also checks every few minutes to update Home Assistant.
6. **Admin password.** Choose the admin password and save your backup codes. Do this within 30 minutes of plugging the unit in: after that, a unit with no admin password shows "Restart to set up" until you unplug it and plug it back in. This stops a stranger in Wi-Fi range from setting it first. Afterwards, the **Who can use this page** card in Settings, **Access**, sets who else can use the page and adds kiosk tablets. See [Access, passwords and kiosks](sign-in.md).
7. **All done.**

**Finish later** leaves the setup for now. It opens again next time you load the page.

## Setting up units for other people

You can install the software on an Atom and hand it to someone with nothing else set:

1. Install it as above, but **skip the Wi-Fi step** at the end.
2. Give them the unit and this page's link.

When they plug it in near their display, it starts the **Openarc Setup** hotspot (see above). They join it from their phone, pick their Wi-Fi, then open `http://openarc.local` and follow the setup steps. Every unit has the same name, `openarc`, so only use one on each Wi-Fi network.
