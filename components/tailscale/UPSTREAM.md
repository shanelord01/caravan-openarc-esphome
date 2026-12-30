# Tailscale component (vendored)

Copied from https://github.com/shanelord01/esphome-tailcat at commit
`999652473e4ba6c45a821d076312a0d804c2ac95` (2026-12-27), MIT licensed
(`licenses/esphome-tailcat-LICENSE`, and `licenses/esphome-tailscale-LICENSE` for the
esphome-tailscale code it is built on). Its fixes since `5f6ec82` (2026-12-21) were brought in
one at a time, so the wording of some comments differs. Its `key_renew` host test is not copied.

The bundled libraries live at the repository root in `microlink/`, where this component's
`__init__.py` expects them (`<repo>/microlink/components/microlink`):

| Library | Author | License |
| --- | --- | --- |
| microlink (Tailscale protocol client) | Cameron Malone | MIT, `microlink/LICENSE` |
| Tailcat server code | Tailscale Inc & contributors | BSD-3-Clause, `licenses/tailcat-LICENSE` |
| wireguard_lwip | Daniel Hope (floorsense.nz) | BSD-style, `microlink/components/microlink/components/wireguard_lwip/LICENSE` |
| X25519 | Daniel J. Bernstein | public domain, `microlink/x25519-license.txt` |

"Tailscale" is a trademark of Tailscale Inc., and "WireGuard" of Jason A. Donenfeld. Neither
project is affiliated with or endorses this code.

## Changes made here

Marked `redarc-rbus-esphome:` in the code.

- esphome-tailcat commit `29bce32` ("Tailcat: allow list that can change at run time", branch
  `claude/runtime-allow-list`), which is not in esphome-tailcat yet: the page's phone pairing
  adds Tailcat clients at run time and looks up which client sent a request
  (`set_tailcat_extra_allow`, `tailcat_client_for_addr`, `tailcat_address`,
  `tailcat_server_key`, and `microlink_tailcat_set_allow` and friends in `ml_tailcat.c`).
- `__init__.py`, `tailscale.h`, `tailscale.cpp`: `auth_key` is optional. With no key in the YAML
  or saved on the device the client does not start and the setup hint says to enter one; saving a
  key (the `VPN Auth Key Override` text entity) starts it.
- `tailscale.cpp`: status wording for people who never see the YAML. The setup hint for a failed connection
  says to check the auth key, and the auth key source reads `Not set` when there is no key.
- `__init__.py`: `CONFIG_ML_ENABLE_CONFIG_HTTPD` is pinned off. That optional microlink HTTP
  server has POST endpoints for Wi-Fi, the auth key and restart; it is off by default and never
  started by this wrapper.
- `__init__.py`: the PSRAM settings (octal mode, 80 MHz) are only set when the YAML has no
  `psram:` block, so they never contradict the board's own.
- `__init__.py`: the common-roots certificate bundle instead of every root (about 100 KB less
  flash), and log level WARN instead of INFO with no per-tag level table.
- `tailscale.h`, `tailscale.cpp`: crash guard. If the unit resets from a crash 3 times in a row
  within 10 minutes of the VPN starting, the VPN is not started again for 10 minutes, or until
  Reconnect is pressed or it is switched on again (the count lives in RAM that survives a reset).
- `tailscale.h`: the VPN Enabled switch keeps its state across restarts (upstream always started
  on).
- `__init__.py`: TLS and the certificate bundle are requested outright.
- `ml_tailcat.c`, `ml_wg_mgr.c`: removing a Tailcat client also drops its pending path probes.
- `microlink.c`, `ml_tailcat.c`, `microlink_internal.h`: with PSRAM, the stacks of `ml_net_io`, `ml_derp_tx`,
  `ml_coord` and Tailcat's relay task (about 48 KB) and the queues are allocated there (`ml_task_create`,
  `ml_queue_create`). Upstream puts them in internal RAM, which Wi-Fi, Bluetooth and the page need. A task
  with its stack in PSRAM parks when it ends and the next start, stop or destroy frees it
  (`vTaskDeleteWithCaps` on the calling task needs a helper task and aborts if it can't make one). Such a task must never reach flash: the cache, and
  with it PSRAM, is off during a flash operation. `ml_wg_mgr` stays internal (it saves peers and the
  WireGuard timestamp floor to NVS), and the firmware confirm in `ml_ota.c` runs on a short-lived helper
  task with an internal stack (`ml_flash_safe`).
- `ml_derp.c`, `ml_net_io.c`, `ml_wg_mgr.c`, `ml_zerocopy.c`, `wireguardif.c`: packet buffers, and the
  WireGuard output copies, are allocated in PSRAM first (`ml_psram_malloc`, `wg_out_buf`). A queue full of
  packets was up to 90 KB of internal RAM.
- `wireguard-platform-esp32.c`: on the first boot after updating from firmware that kept
  `wg_tai_base`, handshake stamps start 30 days above it (that firmware assumed a boot ran under a day), so
  peers do not drop the unit's handshakes as replays.
- `ml_key_renew.h`, `ml_key_renew.c` (new), `ml_coord.c`, `microlink.c`, `microlink_internal.h`,
  `CMakeLists.txt`: when the control plane says the node key has expired, the unit registers with a new
  one and restarts the VPN with it. The old key is kept until the new one is accepted. Also in
  esphome-tailcat; here the NVS access runs through `ml_flash_safe`.
  Long-poll updates are read for the expiry too, a connected unit registers again once the date has
  passed (at most hourly), a refused new key is tried again after five minutes, and the public key is
  derived from the private one at start.
- `tailscale.cpp`, `tailscale.h`: the setup hint says so while Tailscale refuses the unit (a
  used-up auth key), and Reconnect does not end in a reboot then, or while Tailcat's relay is up
  (unless the VPN restarted for lack of memory). A refused key of the wrong kind, such as an API
  access token, gets its own hint, and logs show the kind of key and never a part of it. Also in
  esphome-tailcat.
- `ml_wg_mgr.c`: with Tailcat on, WireGuard starts after 20 seconds without the tailnet, so paired
  phones connect while Tailscale refuses the unit or cannot be reached. The tailnet address is set
  on the interface when it arrives or changes, and cached peers get no path probes before the map.
  Also in esphome-tailcat.
- `nacl_box.c`, `ml_wg_mgr.c`: the shared-key cache grows with `max_peers`, and it and the path probe
  table are in PSRAM (static without `CONFIG_SPIRAM`). Also in esphome-tailcat.
- `microlink.c`, `ml_coord.c`, `tailscale.cpp`: a slot left by a removed peer no longer counts as a peer,
  and the key expiry date is cleared when expiry is turned off. Also in esphome-tailcat.
- `ml_diag.h`, `ml_diag.c` (new), `ml_derp.c`, `ml_net_io.c`, `ml_wg_mgr.c`, `wireguardif.c`,
  `microlink_internal.h`, `tailscale.cpp`: remote access diagnostics. With the VPN Detailed Log switch on,
  each relay connection, each relayed or direct disco, Tailcat join and WireGuard handshake packet (with
  the sender's first 4 key bytes and the path), why one is ignored, each handshake result and a relay
  summary each minute go to the ESPHome log under the tag `vpn_diag`, at most 20 lines a second. The
  release build compiles out the library's own INFO and DEBUG lines, so the switch did nothing visible
  before. Off, it costs one flag check per packet.
- `ml_derp.c`: a relay connection with nothing received for 75 s (relays send a keepalive every 60 s) is
  sent a ping, and reconnected if nothing comes back within 20 s. Before, a connection the network had
  dropped stayed "connected" until a send failed, and relayed packets were lost meanwhile.
- `ml_derp.c`: a relay write may make no progress for 5 s (`ML_RELAY_WRITE_WAIT_MS`) before the
  link is dropped, instead of 500 ms. On a lossy mobile link a resent TCP segment often holds the
  send buffer full for over a second, and the short wait dropped working relay links.
- `ml_tailcat.c`: a Tailcat relay connection still down after the relay task's three tries is dialled
  again, after 5 s and then up to every 60 s (`tc_redial_tick`). Before, an outage longer than those
  tries left the Tailcat relay down until a restart, a region move or a VPN reconnect, while the
  tailnet relay came back through its coordination loop.
- `ml_tailcat.c`, `ml_wg_mgr.c`: a Tailcat client's address list (CallMeMaybe) replaces the one before it
  (`ml_tailcat_accept_endpoints`), and is taken only from the client's own key over the relay. Each start of
  the phone app uses a new port, and old addresses were never dropped, so two starts filled the 8 slots and
  later ones stayed on the relay. All of its list is read, not only the first 8 entries (`ep_read`), as its
  local addresses come after its public ones and can be past the eighth. Tailnet peers are handled as before. Host test:
  `test/tailcat_endpoints_test.c`.
- `wireguard.c`, `wireguard.h`, `wireguardif.c`, `crypto/refc/*`: expired session keys, and what is left of
  a peer's old session nine minutes after its last one, are wiped, and so are the copies made while keys
  are derived, packets are encrypted or the device starts. From smartalock/wireguard-lwip (8db46df, aff369c,
  ca23ec9, 90076a2, cd329e5, f8818c0), without its return to the configured address: `ml_wg_mgr.c` owns the
  endpoint, and that address can be a direct path that no longer works. Also in esphome-tailcat.
- `wireguardif.c`, `wireguard.h`: the WireGuard interface's link stays up after the first session. With it
  down, lwIP sent what a TCP connection to a gone tailnet peer still resends out over Wi-Fi unencrypted.
  Known limit: with a DNS server in 100.64.0.0/10 on the van's network, lookups go into the tunnel after
  the first session, and a dropped connection cannot come back until a restart. Also in esphome-tailcat.
- `ml_tailcat_wire.h`, `ml_tailcat_wire.c`, `ml_wg_mgr.c`, `microlink_internal.h`: newer Tailcat clients send
  an ID that changes with each start of the app. When it changes, the old direct path is dropped and the unit
  answers over the relay, which saves the phone about 5 seconds. Clients up to Tailcat v0.8.0 send none and
  work as before. Also in esphome-tailcat.
- `ml_wg_mgr.c`, `wireguard.h`, `wireguardif.c`, `wireguardif.h`: when a direct path expires its address is
  cleared in WireGuard with or without a session. A peer that came back over the relay could otherwise
  connect and get no data. An address learned only from the peer's packets (`wireguardif_expire_endpoint`)
  goes after 15 seconds with nothing from it, unless the relay is down. Also in esphome-tailcat.
- `microlink.h`, `microlink_internal.h`, `microlink.c`, `ml_wg_mgr.c`, `__init__.py`, `tailscale.h`,
  `tailscale.cpp`: direct connections use a UDP port made from the MAC address (from 49152 up), or
  `wireguard_port`, instead of 51820 on every unit, so two units behind one router can both connect directly.
  Also in esphome-tailcat.
- `ml_coord.c`: the NAT type check compares two different STUN servers and starts over with each session.
  `microlink.c`: every public key is derived from its private one, a key that could not be saved is
  logged, and one that could not be read is not overwritten. `tailscale.cpp`: a restart waits for the old
  instance as long as its teardown can take. Also in esphome-tailcat.

CamM2325's microlink enforces the tailnet's access rules (ACLs) on traffic to the unit by default.
A tailnet whose policy does not let Home Assistant reach the unit stops working until the policy
allows it.

The earlier copy also moved microlink's task stacks into PSRAM. That was for the ESP32-C5 build of
the R-Bus bridge, which has about 38 KB of internal RAM free; the ESP32-S3 boards here have far
more, so microlink's own internal-RAM stacks are kept.

Everything else is unmodified so a newer esphome-tailcat commit can be merged.

## Updating

`.github/workflows/deps.yml` checks esphome-tailcat's `main` every day. A commit at least 3 days
old that is not the vendored one opens an issue naming it; nothing is applied automatically.
Review the changes, then run `.github/scripts/tailscale_update.py apply <sha>`, which merges file
by file from the vendored commit and refuses a commit that is not on `main`. Resolve any conflict
markers, keep `tailscale_update.py check` passing (every release build runs it too), and release
as usual. When you add a patch here, add a check for it to `PATCHES` in `tailscale_update.py`.
