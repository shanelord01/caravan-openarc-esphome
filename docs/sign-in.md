# Access, passwords and kiosks

The page has three kinds of access. You set them up in Settings, **Access**, which only an admin can see.

| Who | What they can do |
|---|---|
| Admin | Everything: Wi-Fi, connection, pairing, switches, remote access, updates, passwords and kiosks |
| Family and friends | See the page, switch things, and change the colours and light or dark |
| Kiosk | A tablet that stays on in the van as a control panel: the same as family and friends, and always signed in |

<p align="center"><img src="images/signin.png" width="260" alt="The sign-in page"></p>

## Admin password

You choose the admin password during setup. Settings other than the colours and light or dark need it.

- On your own phone, open Settings and use **Sign in as admin**. Admin sign-in lasts 15 minutes after your last change, then the page goes back to switching only until you sign in again.
- **Change admin password** signs other admins out of admin. Everyone else stays signed in.

## Who can use the page

Choose in Settings, Access, **Who can use this page**:

- **Anyone:** anyone on the caravan Wi-Fi can see the page and switch things, without signing in. This is the setting after setup.
- **View only:** anyone on the caravan Wi-Fi can see the page, but not switch things.
- **Nobody:** only kiosks and admins can open the page.

## Access password

For family and friends, without giving them the admin password. Set it in Settings, Access, **Set an access password**. While it is set, everyone else signs in once on each device with it, then stays signed in. Kiosks and admins don't need it.

Changing or removing the access password signs out everyone who used it.

## Kiosk tablets

1. On the tablet, open the page and sign in as admin.
2. In Settings, Access, open **Make this device a kiosk**, give it a name such as "Lounge tablet" and confirm.

The tablet stops being an admin. It stays signed in, switches things and changes the colours, and its Settings show only the colours. To remove a kiosk, an admin opens Settings, Access on another device and taps **Remove** next to its name.

The page can't keep the tablet's screen on or stop people leaving the page. Use the tablet's own settings for that: Guided Access on an iPad, screen pinning on Android, or a kiosk browser app.

## Backup codes

When you first set the admin password, the page shows **8 backup codes**. Each one signs you in as admin once if you forget the password. Save them somewhere away from the van, such as a note on your phone or a photo. They are only shown once.

To make a new set, open Settings, Access, **Make new backup codes**, and type the admin password. The old codes stop working.

## Forgot the admin password

1. Type one of your backup codes where the page asks for a password: in Settings, **Sign in as admin**, or on the sign-in page after tapping **Use a backup code instead**.
2. The page asks you to set a new admin password straight away.

## Lost the admin password and the codes

1. Find the button on the unit: the front face of an AtomS3 Lite, the button on the front of an AtomS3R, or the BOOT button on a Freenove board.
2. Hold it for 10 seconds, then let go.
3. Both passwords, the backup codes, kiosks and every sign-in are cleared. Open the page and set a new admin password.

Anyone in the van can do this, so keep the unit somewhere out of reach of visitors.

## What the passwords cover

The passwords protect the page. They do not cover:

- **Home Assistant.** Home Assistant uses its own key, set when you add the unit. Add it to Home Assistant within an hour of plugging it in. After that, a unit with no key refuses new connections until it is restarted. See [Home Assistant](home-assistant.md).
- **The setup hotspot.** While the "Caravan Atom Setup" hotspot is on, anyone nearby can join it and see the Wi-Fi setup page. They can't switch or change anything without signing in.
