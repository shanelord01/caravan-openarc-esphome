# Security

Can someone hack into my REDARC system through this? This page explains what the unit can reach, what protects it, and what you should set up, especially if you store it away from home.

## What the unit can and can't do

- **Mostly, it switches.** It turns on and off what RedVision already lets you switch: lights, pumps, the fridge circuit and so on, and reads the battery, charging and tanks. An admin can also change some battery and charger settings. It can't change how your REDARC system is wired.
- **It isn't on the internet by itself.** The page only works on the same Wi-Fi as the unit. There is no cloud account and no app to sign in to. To reach it from away, you add Tailscale, a private network that only your own devices can join (see [remote access](remote-access.md)). The AtomS3R and Freenove builds can also use Openarc Remote, which goes through a tailcat.dev relay. The relay passes encrypted traffic between the unit and your paired phones and can't read it.
- **It talks to the display over Bluetooth, paired once.** Pairing needs the 6-digit code shown on the display, so it can't be done without seeing the display.

## What protects it

| Layer | What it does |
|---|---|
| Wi-Fi password | Someone has to join the same Wi-Fi before they can even see the page |
| Admin password | Needed for Wi-Fi, connection, pairing, switch setup, remote access, updates and passwords. Set it straight away: until it is set, anyone who reaches the page can set it. A unit with no admin password only takes one in the first 30 minutes after it starts. |
| Who can use this page | Anyone, View only or Nobody for people on the Wi-Fi who haven't signed in. Over Tailscale on the unit and on the setup hotspot, everyone has to sign in. |
| Access password | Optional, for family and friends: they can switch, not change settings |
| Wrong passwords | After 5 wrong tries from one phone or computer, that device waits 30 seconds, doubling up to 15 minutes. After 20 wrong tries across all devices, other devices get one more try a minute. A device signed in as admin, or that signed in as admin since the unit started, isn't held up by that. |
| Home Assistant key | Home Assistant connects with its own encryption key. A unit with no key doesn't listen for Home Assistant at all. An admin presses Add to Home Assistant on the page, and the unit then accepts a key for the first hour after it restarts. |
| Updates | Come only from this project's releases on GitHub, over https, and only if signed with this project's key, which is not kept on GitHub. The only way to upload a file is at the unit's own setup hotspot, by someone with admin access, and it needs the same signature. Installs over USB are not checked, so anyone holding the unit can put other firmware on it. |
| Tailscale | Encrypted from your phone to the unit, and only devices on your tailnet can connect. The unit follows your tailnet's access rules (an ACL). New accounts allow every device on the tailnet to reach it, and each one has to sign in. |

Passwords are stored on the unit as salted hashes, not as the password itself. A signed-in device keeps a random token in a cookie that scripts on other pages can't read.

## Recommended setup for storage away from home

1. **Give the Wi-Fi a strong password,** not the one printed on the router, and use WPA2 or WPA3.
2. **Set Who can use this page to Nobody** in Settings, **Access**. Sign your own phones in as admin, or set an access password for the family. Make a tablet that stays there a [kiosk](sign-in.md#kiosk-tablets).
3. **Use Tailscale for remote access** ([how](remote-access.md)). Never forward a port on the router to the unit: the page has no encryption of its own, so it must not be open to the internet.
4. **Keep the unit out of sight.** Anyone who can reach it can clear the passwords by holding its button for 10 seconds.
5. **Keep the backup codes at home,** not with the unit.
6. **Install updates** when the page says one is ready.

## Things to know

- **The page itself isn't encrypted.** On the Wi-Fi, the page uses plain `http://`, because a small unit on a private network can't get a security certificate. Someone already on your Wi-Fi could in theory see what the page sends, including a password as you type it. That's why the Wi-Fi password matters. Over Tailscale, everything is encrypted.
- **Master power can be turned off from away.** An admin, a phone the admin has allowed, or anyone who can control Home Assistant can do it. If your router or the unit is on RedVision's Master Switch, that cuts your connection until someone turns it back on at the display. To stop a phone, open Settings, **Connection**, **Openarc Remote** and tap **Don't allow**.
- **The setup hotspot.** Whenever the unit can't reach a Wi-Fi network it knows, for example while your router is off, it opens the "Openarc Setup" hotspot, which has no password. Before an admin password is set, anyone who joins sees the Wi-Fi setup page. Once it is set, anyone who joins gets the sign-in page, and choosing a new Wi-Fi network needs the admin password. After that, nobody on the hotspot can see or switch anything without signing in. They can still see the unit's name, version and hardware address, and if an admin has just pressed Add to Home Assistant, that hour's key window (above) is open to them too.
- **The Tailscale key is stored on the unit.** Anyone who takes the unit could read it from the chip. Use a key that only adds this one machine, and remove the unit in the Tailscale admin console if it goes missing.
- **Someone with the unit in their hands** can reinstall it over USB. Your locks are what stop that.

The Openarc firmware is a community project, and Openarc Remote is an independent app. Neither is made, supported or endorsed by REDARC or Zone RV. Use them at your own risk.
