# Access, passwords and kiosks

The page has three kinds of access. You set them up in Settings, **Access**, on the **Who can use this page** and **Admin** cards, which only an admin can see.

| Who | What they can do |
|---|---|
| Admin | Everything: Wi-Fi, connection, pairing, switches, remote access, updates, passwords and kiosks |
| Family and friends | See the page, switch things, dim lights, use the air conditioner, and change the colours and light or dark |
| Kiosk | A tablet that stays on as a control panel: the same as family and friends, and always signed in |

<p align="center"><img src="images/signin.png" width="260" alt="The sign-in page"></p>

## Admin password

You choose the admin password during setup. Settings other than the colours and light or dark need it.

- On your own phone, open Settings and use **Sign in as admin**. Admin sign-in lasts 15 minutes after your last change, then the page goes back to switching only until you sign in again.
- On the **Admin** card, **Admin password**, **Change** signs out every other device that was signed in as admin. Everyone else stays signed in.

## Who can use the page

Choose on the **Who can use this page** card in Settings, **Access**:

- **Anyone:** anyone on the same Wi-Fi as the unit can see the page and switch and dim things, without signing in. This is the setting after setup.
- **View only:** anyone on the same Wi-Fi as the unit can see the page, but not switch things.
- **Nobody:** only kiosks and admins can open the page.

Whichever you choose, only an admin sees the saved Wi-Fi names, the unit's Tailscale address and its log. When **VPN detailed log** is on, phones paired with Openarc Remote get those lines too. Until a new unit has an admin password, anyone who can open its page sees everything.

## Access password

For family and friends, without giving them the admin password. On the **Who can use this page** card, tap **Set** next to **Access password**. While it is set, everyone else signs in once on each device with it, then stays signed in. Kiosks and admins don't need it.

**Change** or **Turn off** signs out everyone who used it. While it is on, the Anyone, View only and Nobody choice is replaced by a note, as everyone needs the password anyway.

## Kiosk tablets

1. On the tablet, open the page and sign in as admin.
2. On the **Who can use this page** card, tap **Add this device** next to **Kiosks**, give it a name such as "Lounge tablet" and confirm.

The tablet stops being an admin. It stays signed in, switches things and changes the colours, and its Settings show only the colours. To remove a kiosk, an admin opens Settings on another device and taps **Remove** next to its name under **Kiosks**.

The page can't keep the tablet's screen on or stop people leaving the page. Use the tablet's own settings for that: Guided Access on an iPad, screen pinning on Android, or a kiosk browser app.

## Backup codes

When you first set the admin password, the page shows **8 backup codes**. Each one signs you in as admin once if you forget the password. Save them somewhere away from the unit, such as a note on your phone or a photo. They are only shown once.

To make a new set, tap **New codes** next to **Backup codes** on the **Admin** card, and type the admin password. The old codes stop working.

## Forgot the admin password

1. Type one of your backup codes where the page asks for a password: in Settings, **Sign in as admin**, or on the sign-in page after tapping **Use a backup code instead**.
2. The page asks you to set a new admin password straight away.

## Lost the admin password and the codes

1. Find the button on the unit: the front face of an AtomS3 Lite, the button on the front of an AtomS3R, or the BOOT button on a Freenove board.
2. Hold it for 10 seconds, then let go. No light shows that it worked: open the page to check. On an AtomS3R, the screen counts down and says when to let go.
3. Both passwords, the backup codes, kiosks and every sign-in are cleared. Open the page and set a new admin password within 30 minutes. After that, the unit won't take one until it restarts.

Anyone who can reach the unit can do this, so keep the unit somewhere out of reach of visitors.

## What the passwords cover

For the whole picture, including remote access and storage away from home, see [security](security.md).

The passwords protect the page. They do not cover:

- **Home Assistant.** Home Assistant uses its own key, set when you add the unit. Add it to Home Assistant within an hour of plugging it in. After that, a unit with no key refuses new connections until it is restarted. See [Home Assistant](home-assistant.md).
- **The setup hotspot.** The "Openarc Setup" hotspot opens whenever the unit can't reach a Wi-Fi network it knows. Once the admin password is set, anyone who joins it gets the sign-in page: sign in as admin to choose a new network. "Who can use this page" doesn't apply there, so guests get nothing on the hotspot. The same goes for Tailscale on the unit ([remote access](remote-access.md), option C).
