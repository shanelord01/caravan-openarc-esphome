# Check the van from anywhere

The Atom's page normally only works on the caravan Wi-Fi. To reach it from home or anywhere else, use [Tailscale](https://tailscale.com), a free private network between your own devices. Pick one of these:

| Option | Needs | Good for |
|---|---|---|
| **A. Tailscale on the caravan router** | A router that runs Tailscale (for example Teltonika RUTX50, RUT241, GL.iNet) | Reaching the Atom and anything else in the van. Works with either Atom. |
| **B. Through Home Assistant** | Home Assistant in the van with the Tailscale add-on | People already using Home Assistant in the van |
| **C. Tailscale on the unit** | An AtomS3R or a Freenove ESP32-S3 board | No router support and no Home Assistant |

In every case, install the **Tailscale app** on your phone and sign in with the same Tailscale account. The van needs internet (Starlink, 4G or 5G) for remote access to work.

## A. Tailscale on the caravan router

These steps are for a Teltonika RUTX50. Other routers are similar.

1. **Make a key.** In the [Tailscale admin console](https://login.tailscale.com/admin/settings/keys), open **Settings**, **Keys**, **Generate auth key**. Leave the options as they are and copy the key.
2. **Set up the router.** In the router's web page, open **Services**, **VPN**, **Tailscale** (install it from **System**, **Package Manager** if it isn't there). Turn it on and paste the key.
3. **Share the caravan network.** In the same Tailscale page, under **Advertise routes**, add the caravan's network, for example `192.168.2.0/24`. (The router's own address tells you this: if it's `192.168.2.1`, the network is `192.168.2.0/24`.)
4. **Approve it.** In the Tailscale admin console, open **Machines**, find the router, open its menu, **Edit route settings**, and tick the route.
5. **Test it.** On your phone, turn Wi-Fi off, turn the Tailscale app on, and open the Atom's address, like `http://192.168.2.124`.

**Give the Atom a fixed address.** In the router, open **Network**, **LAN**, **Static leases** (or DHCP), and give `caravan-atom` a fixed address so the link on your phone keeps working.

**Home and caravan networks with the same numbers.** If your home network uses the same range as the caravan (both `192.168.1.x`, say), your phone can't tell them apart. Change the caravan router's network to something unusual, like `192.168.77.1`, and update the advertised route.

**Access rules.** If your Tailscale account has access rules (an ACL), add a rule letting your own devices reach the caravan route. New accounts allow everything by default.

## B. Through Home Assistant

If Home Assistant runs in the van:

1. Add the Atom to Home Assistant ([how](home-assistant.md)).
2. In Home Assistant, install the **Tailscale** add-on (Settings, Add-ons, Add-on store), start it and sign in.
3. On your phone, use the Home Assistant app with Home Assistant's Tailscale address.

You control the van through Home Assistant's dashboards rather than the Atom's own page.

## C. Tailscale on the unit (AtomS3R or Freenove)

> Tested on a Freenove board. Not yet tested on a real AtomS3R.

1. **Make a key** as in option A, step 1. Turn on **Pre-approved**. If you use tags, add one (for example `tag:caravan`) so the key can't be used to add other machines to your account.
2. On the Atom's page, open **Settings**, **Remote access**, paste the key and save.
3. After a minute, the page shows the Atom's Tailscale address, like `100.101.102.103`. Open `http://` and that address from your phone with the Tailscale app on.

The key is stored on the Atom. Anyone who takes the Atom could read it from the chip, so use a key that only adds this one machine, and remove the Atom in the Tailscale admin console if it is lost.

## Then add it to your home screen

See [home screen](home-screen.md) for which address to use.
