# Put it on your home screen

Added to your home screen, the page opens like an app: full screen, with its own icon in your chosen colours.

The icon always opens the address you added it from, so choose the right address before you add it.

## Which address to use

| How you reach the van | Address to open before adding the icon |
|---|---|
| Only in the van, on the caravan Wi-Fi | `http://openarc.local` (or the unit's address from your router, like `http://192.168.2.124`) |
| In the van and away, with Tailscale on your caravan router | The unit's normal address, like `http://192.168.2.124`. It works in the van, and away whenever the Tailscale app is on on your phone. One icon does both. |
| In the van and away, with Tailscale on the unit (AtomS3R or Freenove) | The unit's Tailscale address, shown in Settings, **Connection**, **Tailscale**, like `http://100.101.102.103`. It works anywhere while the Tailscale app is on. |
| Through Home Assistant | Use the Home Assistant app instead. |

Always type `http://` at the front. The unit has no security certificate, so `https://` addresses will not open.

For the router option, use the number address, not `openarc.local`: `.local` names only work on the same Wi-Fi.

## iPhone and iPad

1. Open the address in **Safari** (other browsers on iPhone can't add an app icon).
2. Sign in.
3. Tap the **Share** button (the square with an arrow pointing up).
4. Scroll down and tap **Add to Home Screen**.
5. Check the name, then tap **Add**.

## Android

1. Open the address in **Chrome**.
2. Sign in.
3. Tap the **three dots** menu at the top right.
4. Tap **Add to Home screen** (or **Install app**), then **Add**.

These steps are also on the page itself, under Settings, **This unit**, **Help and tips**.

<p align="center"><img src="images/help.png" width="260" alt="Help and tips on the page"></p>
