# Tailscale component (vendored)

Copied from https://github.com/Csontikka/esphome-tailscale at release v0.5.38,
commit `aefca52d892d42d6f39018a3b3a05cec6e0824f6` (2026-12-06), MIT licensed
(`licenses/esphome-tailscale-LICENSE`).

The bundled libraries live at the repository root in `microlink/`, where this component's
`__init__.py` expects them (`<repo>/microlink/components/microlink`):

| Library | Author | License |
| --- | --- | --- |
| microlink (Tailscale protocol client) | Cameron Malone | MIT, `microlink/LICENSE` |
| wireguard_lwip | Daniel Hope (floorsense.nz) | BSD-style, `microlink/components/microlink/components/wireguard_lwip/LICENSE` |
| X25519 | Daniel J. Bernstein | public domain, `microlink/x25519-license.txt` |

"Tailscale" is a trademark of Tailscale Inc., and "WireGuard" of Jason A. Donenfeld. Neither
project is affiliated with or endorses this code.

## Changes made here

- `__init__.py`: `disable_telemetry` defaults to `true` (upstream sends anonymous usage events
  to a Cloudflare Worker unless you turn it off).
- `__init__.py`, `tailscale.h`, `tailscale.cpp`: `auth_key` is optional. With no key in the YAML
  or saved on the device the client does not start and the setup hint says to enter one; saving a
  key (the `VPN Auth Key Override` text entity) starts it as before.
- `__init__.py`: `CONFIG_ML_ENABLE_CONFIG_HTTPD` is pinned off. That optional microlink HTTP
  server has unauthenticated POST endpoints (`/api/settings`, `/api/wifi`, `/api/restart`); it is
  already off by default and never started by this wrapper, so it is not in the firmware.
- `microlink/components/microlink/src/ml_coord.c`: the Noise message-2 body buffer is allocated
  at least 3 bytes. A 1-2 byte body after the HTTP headers was followed by a read of
  `3 - body_buf_len` bytes into the exact-size allocation (1-2 bytes written past the end).
  The bytes arrive before the Noise handshake is authenticated, over plain TCP on port 80 for
  Tailscale's own control plane, so anyone on the network path could send them. Worth reporting
  upstream.

- `microlink/components/microlink/src/microlink.c` (+ `ml_derp.c`, `ml_net_io.c`, `ml_coord.c`,
  `ml_wg_mgr.c`, `ml_peer_nvs.c`, `include/microlink_internal.h`): with PSRAM, the five task
  stacks (about 55 KB) and the larger queues are allocated there (`ml_task_create`,
  `ml_queue_create`); upstream put them in internal RAM, more than an ESP32-C5 has free next to
  Wi-Fi, Bluetooth and Zigbee. A task with its stack in PSRAM parks itself when it ends and
  `microlink_stop()` frees it (`vTaskDeleteWithCaps` on itself needs a helper task, and aborts
  without RAM for one). Flash writes from those tasks (the peer cache, a rotated node key) run on
  a short-lived helper task with an internal stack (`ml_flash_safe`): the cache, and with it
  PSRAM, is off during a flash operation.
- `__init__.py`: the PSRAM sdkconfig options (octal mode, 80 MHz) are only set when the YAML has
  no `psram:` block; the ESP32-C5 has quad PSRAM, configured by ESPHome's psram component.
- `tailscale.h`, `tailscale.cpp`: crash guard. If the unit resets from a crash 3 times in a row
  within 10 minutes of the VPN starting, the VPN is not started again until Reconnect is pressed
  or it is switched on again (the count lives in RAM that survives a reset).

- `tailscale.h`: the VPN Enabled switch restores its state (upstream always started on).

- Tailcat beside the tailnet, from https://github.com/shanelord01/esphome-tailcat (upstream v0.5.38
  plus its Tailcat commits, branch `side-by-side` at the commit named in this repository's commit
  message). Its files are `microlink/components/microlink/src/ml_tailcat*.c`,
  `include/ml_tailcat*.h` and `test/`; in the upstream files its hooks are marked
  `esphome-tailcat:` (that project's `docs/upstream.md` lists them). Merged here file by file with
  the changes above. Two changes of this project's on top of it: Tailcat's two relay tasks take
  PSRAM stacks like the tailnet's (`ml_tailcat.c`, `free_parked_tasks`), and the Tailcat-alone
  coord task ends with `ml_task_delete_self()`. Tailcat's short-lived map task keeps an 8 KB
  internal stack: it ends within seconds, and a PSRAM stack would have to park until the VPN
  stops.

Everything else is unmodified so a newer upstream release can be diffed and merged.

## Updating

`.github/workflows/deps.yml` checks upstream every day. A release at least 3 days old opens an
issue naming its commit; nothing is applied automatically. Review upstream's changes, then run
`.github/scripts/tailscale_update.py apply <tag> --commit <sha>`, which merges file by file from
the vendored commit and refuses if the tag no longer points at the reviewed commit. Resolve any
conflict markers, keep `tailscale_update.py check` passing (every release build runs it too), and
release as usual.
`UPSTREAM_VERSION` holds the release the vendored code is at. When you add a patch here, add a
check for it to `PATCHES` in `tailscale_update.py`.
- `microlink/components/microlink/src/ml_coord.c`, `fetch_server_pubkey()`: the control server's
  Noise key is only fetched for a custom `login_server` (Tailscale's own control plane uses the key
  built into `ml_noise.c`, so nothing is fetched). For an `http://` login_server that fetch is plain
  HTTP, which anyone on the path could alter, so it now logs a warning. If the fetch is ever used
  for Tailscale's own host it goes over HTTPS on 443.
- `microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c`: a WireGuard cookie
  reply no longer moves the peer's endpoint (wireguard-go and the Linux kernel do not either).
  Anyone who sees our handshake initiation can forge one, and since v0.5.29 it would also have
  counted as proof that the direct path works, keeping traffic pointed at the forged address for
  30 s. Worth reporting upstream.
- `microlink/components/microlink/src/ml_derp.c`, `dispatch_derp_frame()`: the PONG to a relay
  PING goes through the writer's queue. It used to be written straight from the reader task, so
  two tasks could call `mbedtls_ssl_write` on the same session at once. Worth reporting upstream.
- `microlink/components/microlink/src/ml_stun.c`, `ml_stun_parse_response()`: a STUN response is
  accepted only while a probe is outstanding and its transaction ID matches. An unsolicited one
  could set the endpoint the unit advertises to every peer. Worth reporting upstream.
- `microlink/components/microlink/src/ml_peer_nvs.c`, `load_table()`: a saved peer cache whose
  count is larger than the table, or than the entries stored, is discarded, and a cached peer's
  endpoint count is capped at the two that are stored. Worth reporting upstream.
