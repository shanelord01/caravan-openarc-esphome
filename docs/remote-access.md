# Check it from anywhere

The unit's page normally only works on the same Wi-Fi as the unit. To reach it from home or anywhere else, use [Tailscale](https://tailscale.com), a free private network between your own devices. Pick one of these:

| Option | Needs | Good for |
|---|---|---|
| **A. Tailscale on your router** | A router that runs Tailscale (for example Teltonika RUTX50, RUT241, GL.iNet) | Reaching the unit and anything else on that network. Works with any of the boards. |
| **B. Through Home Assistant** | Home Assistant on the same network as the unit, with the Tailscale add-on | People already using Home Assistant there |
| **C. Tailscale on the unit** | An AtomS3R or a Freenove ESP32-S3 board | No router support and no Home Assistant |

In every case, install the **Tailscale app** on your phone and sign in with the same Tailscale account. The unit needs internet (Starlink, 4G or 5G) for remote access to work, left on while you are away.

**Don't forward a port instead.** Opening a port on the router to the unit puts its page on the internet with no encryption. Tailscale opens nothing on the router: only devices signed into your account can reach the unit, and the connection is encrypted the whole way. See [security](security.md).

**Turning something on from home.** Open the page through Tailscale and tap the switch, the same as when you are there. The fridge, for example, can be running before you leave home.

**Openarc Remote is optional.** It's a paid app that reaches the unit with no Tailscale account, and needs an AtomS3R or a Freenove board. You don't need it: the unit's web page is free and will stay free, on the same Wi-Fi as the unit and over Tailscale. The app is on the [App Store](https://apps.apple.com/app/id6848922802) and [Google Play](https://play.google.com/store/apps/details?id=app.openarc.remote), and details are at [openarc.au](https://openarc.au).

## A. Tailscale on your router

These steps are for a Teltonika RUTX50. Other routers are similar.

1. **Make a key.** In the [Tailscale admin console](https://login.tailscale.com/admin/settings/keys), open **Settings**, **Keys**, **Generate auth key**. Leave the options as they are and copy the key.
2. **Set up the router.** In the router's web page, open **Services**, **VPN**, **Tailscale** (install it from **System**, **Package Manager** if it isn't there). Turn it on and paste the key.
3. **Share the router's network.** In the same Tailscale page, under **Advertise routes**, add the router's network, for example `192.168.2.0/24`. (The router's own address tells you this: if it's `192.168.2.1`, the network is `192.168.2.0/24`.)
4. **Approve it.** In the Tailscale admin console, open **Machines**, find the router, open its menu, **Edit route settings**, and tick the route.
5. **Test it.** On your phone, turn Wi-Fi off, turn the Tailscale app on, and open the unit's address, like `http://192.168.2.124`.

**Give the unit a fixed address.** In the router, open **Network**, **LAN**, **Static leases** (or DHCP), and give `openarc` a fixed address so the link on your phone keeps working.

**Two networks with the same numbers.** If your home network uses the same range as the router the unit is on (both `192.168.1.x`, say), your phone can't tell them apart. Change that router's network to something unusual, like `192.168.77.1`, and update the advertised route.

**Access rules.** If your Tailscale account has access rules (an ACL), add a rule letting your own devices reach that route. New accounts allow everything by default.

## B. Through Home Assistant

If Home Assistant runs on the same network as the unit:

1. Add the unit to Home Assistant ([how](home-assistant.md)).
2. In Home Assistant, install the **Tailscale** add-on (Settings, Add-ons, Add-on store), start it and sign in.
3. On your phone, use the Home Assistant app with Home Assistant's Tailscale address.

You control it through Home Assistant's dashboards rather than the unit's own page.

## C. Tailscale on the unit (AtomS3R or Freenove)

> Tested on a Freenove board and on an AtomS3R in a van.

1. **Make a key** as in option A, step 1. Leave **Reusable** off so the key only adds this one unit. Turn on **Pre-approved** if your account approves new devices by hand. If you use tags, add one (for example `tag:caravan`).
2. On the unit's page, sign in as admin, open **Settings**, **Connection**, **Tailscale**, paste the key and tap **Save key**. The page asks first if it doesn't look like an auth key, for example an API access token.
3. After a minute, the page shows **Connected** and the unit's Tailscale address, like `100.101.102.103`. It also appears in the admin console under **Machines**. If it says **Needs approval** there, approve it.
4. Open `http://` and that address from your phone with the Tailscale app on.
5. Sign in, as admin or with the access password. Over Tailscale on the unit, the page always asks: **Who can use this page** doesn't apply. The unit follows your tailnet's access rules (an ACL), so a device can open the page only if a rule lets it reach the unit. New accounts allow every device, and then the sign-in is what keeps them out.

**Stop it dropping off after a few months.** A device added with an untagged key gets a node key that expires (180 days by default). The unit then registers again by itself, but only if the auth key saved on it is reusable and still valid. Otherwise it goes offline on that date, and its page asks for a new auth key. In the admin console, open **Machines**, the unit's menu, **Disable key expiry**. Devices added with a tagged key don't expire.

**Relay region.** On mobile data your phone usually can't reach the unit directly, so the traffic goes through a Tailscale relay. The unit picks its relay the way Tailscale's own apps do: it measures every relay region, uses the fastest, and moves only when another is clearly faster (at least 10 ms and a third). Firmware before this version used Sydney. To fix a region in your own YAML, add `netcheck_override: false` and `derp_region:` with its number under `tailscale:`, for example `5` for Sydney (regions are listed at https://login.tailscale.com/derpmap/default). The old `tailscale_derp_region` substitution no longer does anything.

The key is stored on the unit. Anyone who takes the unit could read it from the chip, so use a key that only adds this one machine, and remove the unit in the Tailscale admin console if it is lost.

## Then add it to your home screen

See [home screen](home-screen.md) for which address to use.
