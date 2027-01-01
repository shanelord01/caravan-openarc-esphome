# Build your own app

How a phone app talks to the unit: pairing, the web API and live updates, and what each reading means. Openarc Remote uses this interface, and any other app can too. This page is under the MIT licence, like the rest of this repository. Openarc Remote is a separate app, and this licence doesn't cover it.

The unit is ESPHome firmware, so most of the API is ESPHome's own [web server API](https://esphome.io/web-api/). This page covers what the unit adds to it.

## Two ways in

| Route | Who it's for | Access |
|---|---|---|
| The unit's Wi-Fi, at the unit's address or `openarc.local` | Any phone or computer on that network | Whatever the sign-in gives it, like the page (see [access](sign-in.md)) |
| Remote access through [Tailcat](https://tailcat.dev) | Phones paired with the unit | Family access: see everything, switch outputs and lights, run the aircon. No settings |

Through Tailcat a paired phone needs no password. On the unit's Wi-Fi it is like any other device. The unit knows it by its Tailcat key, whatever cookie it sends, and never gives it admin.

Remote access needs a unit with remote access turned on (the AtomS3R or the Freenove board) and a Tailcat client in your app. The unit's side of Tailcat is described in [esphome-tailcat](https://github.com/shanelord01/esphome-tailcat/blob/main/docs/tailcat.md).

## Pairing

Pairing happens on the unit's Wi-Fi, and the unit's admin approves each phone.

1. The admin opens Settings, **Connection**, **Openarc Remote**, and taps **Pair a phone**. The page shows a QR code that lasts 5 minutes.
2. The app scans it and reads the link.
3. The app checks the unit with `GET /app/v1/info`, then asks to pair with `POST /app/v1/pair`.
4. Both the app and the page show the same check code, like `5PPF-FDA9-5FYY`. The admin checks they match and taps **Approve**.
5. The app sees `approved` and connects to the unit through Tailcat.

### The QR code

The QR code holds a link:

```
openarc-remote://pair#<payload>
```

The payload is base64url (no padding) of a JSON object:

| Field | What it is |
|---|---|
| `v` | Always `1` |
| `k` | `2` on firmware that uses the long check code. Missing on older firmware |
| `a` | The unit's Tailcat address. It holds a pre-shared key, so keep it like a password |
| `c` | The one-time code: 22 characters, used once, gone after 5 minutes |
| `n` | The unit's name |
| `l` | The unit's address on its Wi-Fi, such as `192.168.4.20` |

### GET /app/v1/info

Open to anyone on the unit's Wi-Fi. A unit without remote access answers `404`.

```json
{"unit": "a0:b1:c2:d3:e4:f5", "name": "Openarc", "firmware": "1.09.00", "api": 1, "key": "1A2B3C4D5E6F7A8B"}
```

`key` is the first 8 bytes of SHA-256 of the unit's Tailcat public key, in upper case hex. Decode the address from the QR code (`tc`, then base64url CBOR), hash its `p` the same way, and pair only if the two match. If `key` is empty or different, don't send the code: you may be talking to another device. It is empty while remote access isn't running. `api` is the version of this interface.

### POST /app/v1/pair

Send JSON with `Content-Type: application/json`, at most 1 KB:

```json
{"v": 1, "k": 2, "code": "<c from the QR code>", "public_key": "nodekey:<64 hex characters>", "name": "Sam's iPhone"}
```

Send `"k": 2` only when the QR code has it. `public_key` is your app's Tailcat node key. `name` is 1 to 64 characters, shown to the admin.

| Answer | Meaning |
|---|---|
| `202 {"request": "<16 hex>", "check": "5PPF-FDA9-5FYY", "k": 2, "expires_in": 300}` | Waiting for the admin. Show the check code |
| `400` | The request isn't valid |
| `403` | Sent through Tailcat. Pairing is on the unit's Wi-Fi only |
| `410` | The code is wrong, used or expired. Ask for a new QR code |
| `429` with `wait` | Too many wrong codes from this phone, or four requests are open. Try again after `wait` seconds |

Every error answer is JSON with an `error` to show.

The check code is SHA-256 of these bytes, one after the other: the 14 characters `openarc-pair-2`, one zero byte, the 32 raw bytes of your node key, and `c` from the QR code as its 22 characters (not decoded). Take the first 60 bits, highest first, as 12 groups of 5, each written with the alphabet `0123456789ABCDEFGHJKMNPQRSTVWXYZ`, and split them `XXXX-XXXX-XXXX`. Work it out in the app and show that, so the admin compares two codes made on different devices.

To check your code, the key `000102...1e1f` (32 bytes, counting up from 0) with 22 times `A` as `c` gives `5PPF-FDA9-5FYY`.

When the QR code has no `k`, leave it out of the request. Older firmware and its page use a short code: SHA-256 of the 32 raw bytes of your node key, first 3 bytes in upper case hex, split `XXX-XXX`. When the QR code has `"k": 2`, never show the short code: the long one is what stops another device on the unit's Wi-Fi from posing as your phone.

A wrong code while a QR code is open counts as a wrong password try, with the same wait (see [security](security.md)).

### GET /app/v1/pair/{request}

Poll every second or two until the answer changes.

```json
{"status": "pending"}
```

`status` is `pending`, `approved`, `rejected` or `expired`. A request not answered in 5 minutes expires. The answer can be read for at least a minute after it is given, up to 5 minutes, then the request returns `404`.

Once approved, your app's key is allowed in and the unit answers it through Tailcat. The unit keeps 8 phones. With 8 paired, the admin must remove one before approving. Pairing the same key again replaces its entry.

### Losing access

The admin can remove one phone in Settings, **Connection**, **Openarc Remote**, or reset remote access, which gives the unit a new address and drops every phone. Either way the unit stops answering that key. Your app should then offer to pair again.

## Reading and switching

Through Tailcat, the unit's address is `fd7a:115c:a1e0::/48` followed by the first 10 bytes of its Tailcat WireGuard public key (`p` in its address), in brackets in a URL: `http://[fd7a:115c:a1e0:...]/`. On the unit's Wi-Fi, use `l` from the QR code, or `openarc.local`.

Entity paths are ESPHome's: `/<domain>/<name>` with the entity's name, URL encoded.

| Request | What it does |
|---|---|
| `GET /sensor/Battery%20Voltage` | One reading: `{"id": "sensor/Battery Voltage", "value": 12.84, "state": "12.840 V"}` |
| `POST /switch/Module%201%20Output%203/turn_on` | Also `turn_off` and `toggle` |
| `POST /number/Module%201%20Output%206%20Brightness/set` with body `value=40` | A dimmable light's brightness, 1 to 100 |
| `POST /climate/Air%20Conditioner/set` with body `mode=COOL` or `target_temperature=24` | The aircon, where there is one |
| `POST /button/Check%20Now/press` | Read the display now, when nothing keeps it connected |
| `GET /events` | Live updates (below) |

Post form fields as `application/x-www-form-urlencoded`. Send a `Content-Length` on every POST, 0 for an empty body: without it the unit answers `411`. A request that isn't allowed gets `401` (sign in first) or `403` with a JSON `error` to show the user.

Turning on an output that RedVision's Master Switch holds off gets `423`, with a JSON `error` and `"locked": true`. The same goes for `toggle` and for setting its brightness, since a level turns the light on. The unit sends nothing to RedVision, then sends the switch's real state again on `/events`. `All Lights` gets `423` only when every light in it is locked. Otherwise it switches the rest. Turning off always works. In the first seconds after the unit connects to the display it also sends no switch-on until RedVision has reported that output: the answer is `200`, and the real state follows on `/events`.

POSTs, and reads from a device that isn't signed in, are refused when the `Host` header names another website. An IP address, a single-word name, or a name ending in `.local`, `.lan`, `.home`, `.home.arpa`, `.internal`, `.localdomain`, `.fritz.box`, `.router` or `.ts.net` is fine. Apps that send no `Origin` header pass the cross-site check.

### What family access can change

Switching an output, `All Lights`, a light's brightness, the aircon, `Check Now`, `Page Theme` and `Page Mode`. Master power needs the admin's OK for each phone (below). Everything else, such as `Display Connection`, `Battery Type` or `Restart`, needs the admin, signed in on the unit's Wi-Fi.

### Master power (Beta)

A paired phone can turn RedVision's Master Switch on or off from anywhere, if the admin has allowed it for that phone: Settings, **Connection**, **Openarc Remote**, **Allow master power**. It is off for every phone to start with. Every request goes through Tailcat.

1. After the user confirms, `GET /app/v1/master`. Older firmware answers `404`: leave the control out.

   ```json
   {"v": 1, "allowed": true, "state": "on", "anywhere": true, "ticket": "<text>", "change": {"id": "<16 hex>", "do": "on", "status": "done"}}
   ```

   `state` is `on`, `off`, `partly` when the IO modules differ, or `unknown`. `change` is the last change the unit accepted, from a phone, the page or Home Assistant, or `null` if there has been none since it started. Without `"anywhere": true` the unit runs 1.09.10, see below.
2. Straight away, `POST /app/v1/master/set` with `do=on` or `do=off`, `id=<16 lowercase hex you make for this press>` and `ticket=<from step 1>`. Send no `Origin` header. The unit answers `202 {"id": "<id>"}` and sends the command to RedVision once.

   If step 1 took more than a few seconds, stop and let the user press again. The ticket works for 15 seconds, and only until master power changes or the unit accepts another change. So a request held up on a slow link can't switch it later. The same `id` again, while it is still the last change, gets the same `202` and nothing more is sent.
3. Read `GET /app/v1/master` until `change.status` is `done` or `unconfirmed`. `done` means every module the command went to reports it. `unconfirmed` means 10 seconds passed without that. The change may still have worked, so tell the user to check the display. If the `id` isn't yours, someone made a newer change, and `null` means the unit has restarted: show `state` and stop waiting.

Never send a request again by yourself. If the answer is lost, read the state and look for your `id`.

**Turning master power off can cut the internet, or the unit's own power, if they are on the Master Switch. It can't be turned back on from away then.** Tell the user before you turn it off.

**Shown or hidden:** show master power whenever `allowed` is true. The `Page Layout` texts can have an entry `master~<name>~<icon>~<shown>`. Use its name and icon if they aren't empty. Ignore `<shown>`: it only says whether the unit's own page shows master power.

Refusals have a `reason` next to the `error`:

| Answer | `reason` |
|---|---|
| `403` | `not_allowed`: the admin hasn't allowed this phone. `not_tunnel`: this needs a paired phone, through Tailcat |
| `409` | `not_connected` to the display, `storage_mode`, `no_master` (no module has reported one), `busy` (another change is under way), `stale` (the ticket is too old, or master power changed since) |
| `400` | The request isn't valid |

**Units on 1.09.10** only take it on the unit's Wi-Fi, with a one-time token. A router that shares that network over Tailscale puts a phone on it from anywhere. Later firmware still accepts this. `POST /app/v1/master` with `do=on` or `do=off`, through Tailcat, answers `{"id": "<16 hex>", "token": "<22 characters>", "at": "192.168.4.20", "expires_in": 15}`. Then `POST http://<at>/app/v1/master/confirm` with `token=<token>`, over the unit's Wi-Fi and not through Tailcat, with no `Origin` header, answers `202 {"id": "<id>"}`. Extra refusals: `403` `not_wifi`, `409` `no_wifi` (the unit isn't on Wi-Fi), `410` `token` (missing, wrong, used or older than 15 seconds), and `429` with `wait` after too many wrong tokens or passwords.

### Load names and Step by step (Beta)

`GET /auth/loads` has the names the owner gave things without a switch:

```json
{"loads": {"3.6": {"c": "f", "a": 4.0}}, "saved_base": 2.1,
 "items": [{"name": "Router", "always": 1}, {"name": "Roof fan", "a": 0.3}]}
```

`always` marks what's always on. The others come and go, and `a` is the amps the owner measured. In `loads`, a water pump (`"c": "p"`) has `a` with the taps closed and `p` with one open, once measured. `"w": 1` marks an output that comes on by itself with another, so its draw counts as the other's and it isn't in `Load Split`. `items` is left out for anyone who isn't signed in or paired. Older firmware answers `400`.

[Step by step](loads.md#step-by-step-beta) (Beta) itself runs on the unit's page and needs an admin, so an app can't start it. While it runs, `GET /auth/loads` also has `test`, whose `step` is `done` once it has finished (its results are for an admin only), and `Load Split` has `test=1` while it's switching things. Anyone who can use the switches can stop it: `POST /auth/loads/stop` with `do=stop`. The unit then turns back on what was on before, by itself.

### Level sensor

`Level Sensor` is a text reading, `Set up` or `Not set up`. Once it's set up, `GET /auth/level?open=1` has the readings. Send `open=1` only while you show them, about twice a second, as it makes the unit connect to the sensor. It lets go 30 seconds after the last one. Add `wake=1` once when your screen opens, or to try again.

```json
{"state":"live","set":true,"motor":false,"units":"mm","roll":1.40,"pitch":-0.60,
 "side":{"lean":"left","deg":"1.4°","by":"50 mm"},
 "front":{"nose":"down","deg":"0.6°","by":"45 mm"},
 "rain":{"side":{"lean":"left","deg":"1.0°","by":"35 mm"},"front":{"nose":"up","deg":"1.5°","by":"120 mm"},"here":false},
 "hitch":{"at":1798761600,"do":"raise","by":"45 mm"}}
```

- `state`: `off` (not set up), `connecting`, `live`, `none` or `other` (no reading), or `paused` after 10 minutes without movement. The rest of the readings are there only when it's `live`.
- `roll` is over 0 with the right side high, seen from behind. `pitch` is under 0 with the hitch end low.
- `side.lean` is the low side, `left` or `right`. `front.nose` is `up` or `down`. Both are empty when level. Show them as how the van sits, not as something to fix.
- `by` is how much higher one side or end is than the other, in the owner's units, or empty with no size entered.
- `rain` is there once a rain position is saved, with the same `side` and `front` as it was then. `here` is true while the van sits at it, and is there only when `live`.
- `hitch` is there once a height is saved. `at` is when, in seconds since 1970, or 0 if the unit didn't know the time. `do` is which way to wind the hitch to get back to it, `raise` or `lower`, or empty when it's there.

`POST /auth/level` with `do=save` or `do=clear` saves or clears the hitch height. Add `val=rain` for the rain position. It answers the same way, or 409 with an `error` to show.

### Signing in on the unit's Wi-Fi

An app that isn't paired can sign in like the page: `POST /auth/login` with `password=<password>` (add `keep=0` for a sign-in that ends when the app closes). The unit sets a cookie. Send it back with each request. `GET /auth/state` says where you stand:

```json
{"set": true, "access": true, "guest": "view", "signed_in": true, "role": "user", "level": 2, "admin": false, "codes": 8, "recovered": false}
```

`level` is 0 (nothing), 1 (view), 2 (switch) or 3 (admin). An admin sign-in drops to 2 after 15 minutes without an admin change. A wrong password gets `401`, and too many get `429` with `wait`.

## Live updates

`GET /events` is a server-sent event stream.

| Event | Data |
|---|---|
| `state` | JSON for one entity, as `GET` returns it, each time it changes. The first ones after connecting give every entity, with its `name`, `entity_category` and `uom`. The saved Wi-Fi names, `VPN IP` and `VPN Setup Hint` only go to the admin. By their own address, anyone else gets `403` |
| `ping` | Every 10 seconds. If nothing arrives for 30 seconds, the stream is dead: reconnect |
| `log` | The unit's log lines, for the admin. Paired phones over Tailcat get only those of **VPN detailed log**, when it is on. Ignore them |

Ignore any other event.

On **Connect when in use**, the unit stays connected to the RedVision display while any stream is open, and lets go 2 minutes after the last one closes. Send `Accept: text/event-stream`, or the stream may not count. Close the stream when your app leaves the front, or the RedVision app can't connect.

A phone loses the stream when it sleeps or changes network. Reconnect when the app comes back to the front.

## What the readings mean

The list of entities and what each one is: [Home Assistant, what you get](home-assistant.md#what-you-get). Only the entities a unit has appear: if `/sensor/Module%202%20Tank%201` gives `404`, that tank isn't there.

Each reading's unit is in its `state` text, and in `uom` with `?detail=all`. `Battery Current` and `Battery Power` are negative while the battery discharges. A sensor the unit has no reading for yet has `value` null and `state` `NA`.

### Text readings

| Entity | Format |
|---|---|
| `Charging Stage` | One of: Not Charging, Desulphation, Soft Start, Boost, Absorption, Battery Test, Equalise, Float, Maintenance, Recovery, Charge Back, Limp Mode (Battery Not Configured) |
| `Battery Time Status` | What to say about the battery's time: `Time left` (minutes in `Battery Time Left`), `Over 2 days left`, `Time to full` (minutes in `Battery Time to Full`), `Charging slowly`, `Holding steady`, `Working it out`, `Timing a charge` (a lead-acid battery's first full charge), `Nearly full`, `Full`, `Over 2 days to full`, `At or under cutoff`. Empty when it can't be known. These words won't change. Use a time only with its own status. `Battery Cutoff` (number) is the charge the time left counts down to ([how it works](battery-time.md)) |
| `Active Faults` | `None`, or faults joined with `; `, each as `Title (0x0210)` |
| `Battery Hourly Log` | Comma separated, newest first. %, one an hour, about 24 hours. 250 means the battery was calibrating |
| `Battery Daily Lowest Log`, `Battery Daily Highest Log` | As above, one a day, about 30 days |
| `Solar Hourly Log`, `Solar Daily Log` | Comma separated, newest first, Wh per hour or per day |
| `Switch Names` | `48.15=Fridge; 48.16=Water pump`: the name RedVision gives each output, by `node.channel` |
| `Channel Map` | `Module 1 Output 3=48.15;Module 1 Tank 1=48.1`: the `node.channel` behind each output and tank entity. `!` at the end means hidden unless the admin shows it. The last two entries are always `Master Switch=ha!` and `Install Updates Automatically=ha!`, which aren't outputs. Leave both out. The second is a setting, changed in Settings on the unit's page. The first is for Home Assistant, and changing it over the web gets `403`. For that, use [master power](#master-power-beta) instead |
| `Module Types` | `48=Rogue;49=Prime`, or `IO module` for a type not known yet: the type of each IO module, by node |
| `Fixed Channels` | `48.12 49.14`: outputs the system holds on or off itself, so switching them does nothing. `none` if there are none |
| `Fitted In` (select) | `Caravan`, `Camper`, `Motorhome`, `4WD` or `Unit name`: what the unit is fitted in, for your app's wording. These words won't change. For `Unit name`, use the unit's name or general wording. Older firmware doesn't have it: use `Caravan` |
| `Master Power` | `On`, `Off` when RedVision's Master Switch holds its outputs off, or `Partly off` when the IO modules differ. Empty until the unit has heard it, and on a type of module it doesn't know. Keeps its last value in Storage mode |
| `Locked Outputs` | `48.16 48.17`: outputs the Master Switch holds off. The unit refuses to turn them on (`423`) until master power is back. `none` if there are none |
| `Learned Loads` | `base=0.40;1.3=1.80/12;2.6=4.10/5f;`: the load with nothing switched on, then by `module.output` the amps each output draws and how many times it was measured. `f` marks a load that cycles by itself, like a fridge ([how it works](loads.md)) |
| `Load Split` | `total=8.70;mixed=2.10;base=2.10;3.6=4.00;3.8=2.60;steady=1;`: the finished split, in amps, so your app doesn't have to work it out. `total` is the load it was worked out from, a 30 second average, and `mixed` plus the `module.output` parts add up to it. Only outputs that are on and learned are listed. Then, only when they apply: `steady=1`, steady enough to learn a switch now; `hold=3.8s`, the output that keeps the baseline from being worked out; `test=1`, Step by step is switching things, but not once it's putting them back. Skip any other name you don't know. Empty with no readings. Older firmware doesn't have it: use `Learned Loads` with `Load Current` |

To show an output with its RedVision name, look up its `node.channel` in `Channel Map`, then that in `Switch Names`.
