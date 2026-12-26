#!/usr/bin/env python3
"""Keep the vendored Tailscale component (esphome-tailcat, with microlink) up to date.

esphome-tailcat has no releases, so this follows a branch (BRANCH) by commit.

  tailscale_update.py latest [--min-age-days N]   the branch's newest commit, printed only if it has
                                                  changes the vendored commit lacks and is at least
                                                  N days old
  tailscale_update.py apply SHA                   apply upstream's changes since the vendored
                                                  commit on top of this tree (3-way), then check.
                                                  SHA is the full commit that was reviewed
  tailscale_update.py check                       confirm this project's own patches are present
  tailscale_update.py notes OLD NEW               upstream commits between two commits

The vendored commit is in components/tailscale/UPSTREAM_VERSION. `apply` exits 1 when a change
does not apply cleanly (conflict markers are left in place) or a patch check fails.
"""
import argparse
import datetime
import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.request

UPSTREAM = "shanelord01/esphome-tailcat"
BRANCH = "main"
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
VERSION_FILE = os.path.join(ROOT, "components", "tailscale", "UPSTREAM_VERSION")
UPSTREAM_MD = os.path.join(ROOT, "components", "tailscale", "UPSTREAM.md")
# Upstream paths that are vendored here. Everything else upstream (docs, examples, CI) is not.
PATHS = ["components/tailscale", "microlink/components"]

# This project's changes to the vendored code (see UPSTREAM.md). An upstream update must not drop
# any of them. Each entry: file, text that must be present, what it protects.
PATCHES = [
    ("components/tailscale/tailscale.cpp", "if (!this->has_auth_key() && !this->tailcat_) {",
     "auth key optional (entered on the page, kept on the unit)"),
    ("components/tailscale/__init__.py", 'add_idf_sdkconfig_option("CONFIG_ML_ENABLE_CONFIG_HTTPD", False)',
     "unauthenticated microlink config server kept out of the firmware"),
    ("components/tailscale/__init__.py", 'if "psram" not in CORE.config:',
     "PSRAM settings left to the board's psram: block"),
    ("components/tailscale/__init__.py", 'add_idf_sdkconfig_option("CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_DEFAULT_CMN", True)',
     "common-roots certificate bundle (less flash)"),
    ("components/tailscale/tailscale.cpp", 'status = "Not set";',
     "auth key source reads Not set when there is no key"),
    ("components/tailscale/tailscale.cpp", '"Connection failed: check the auth key"',
     "connection failed text without the YAML key advice"),
    ("components/tailscale/tailscale.cpp", "GUARD_MAX_CRASHES",
     "crash guard (VPN paused after 3 crashes in a row)"),
    ("components/tailscale/tailscale.h", "this->parent_->restore_enabled(on);",
     "VPN Enabled switch keeps its state across restarts"),
    ("microlink/components/microlink/src/ml_tailcat.c", "esp_err_t microlink_tailcat_set_allow(",
     "Tailcat allow list that changes at run time (phone pairing)"),
    ("microlink/components/microlink/src/ml_tailcat.c", "ml_wg_forget_probes(i);",
     "a removed Tailcat client's pending path probes are dropped"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "ml_tailcat_wg_tick(ml);",
     "a phone removed from the allow list loses its tunnel straight away"),
    ("components/tailscale/tailscale.cpp", "bool TailscaleComponent::tailcat_client_for_addr(",
     "Tailcat client lookup used by the page's sign-in"),
    ("microlink/components/microlink/src/microlink.c", "ML_TASK_BIT_COORD,   true }",
     "VPN task stacks and queues in PSRAM (internal RAM for Wi-Fi, Bluetooth and the page)"),
    ("microlink/components/microlink/src/ml_tailcat.c", "ML_TASK_DERP_TX_PRIO, NULL, ML_TASK_DERP_TX_CORE, true)",
     "Tailcat relay task stack in PSRAM"),
    ("microlink/components/microlink/src/ml_ota.c", "ml_flash_safe(confirm_now, NULL)",
     "firmware confirm runs on an internal stack (flash access)"),
    ("microlink/components/microlink/src/ml_net_io.c", "ml_psram_malloc(n)",
     "VPN packet buffers in PSRAM"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c", "wg_out_buf(q->tot_len)",
     "WireGuard packet copies in PSRAM"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguard-platform-esp32.c",
     "ts_load_legacy_base", "handshake stamps start above the old firmware's saved base"),
    ("microlink/components/microlink/src/ml_coord.c", "ml_key_renew_expired(ml)",
     "an expired Tailscale node key is replaced"),
    ("microlink/components/microlink/src/ml_key_renew.c", "ml_flash_safe(fn, &k)",
     "the new node key is saved from an internal stack (flash access)"),
    ("microlink/components/microlink/src/microlink.c", "if (!p->active) return ESP_ERR_NOT_FOUND",
     "a slot left by a removed peer is not counted"),
    ("microlink/components/microlink/src/ml_coord.c", "ml->key_expiry_epoch = expiry_epoch;",
     "the key expiry date is cleared when expiry is turned off"),
    ("microlink/components/microlink/src/ml_coord.c", "        parse_key_expiry(ml, node);",
     "long-poll updates are read for key expiry"),
    ("microlink/components/microlink/src/ml_coord.c", "ml_key_renew_due(ml, (int64_t)time(NULL), now)",
     "a connected unit registers again once its key's expiry date has passed"),
    ("microlink/components/microlink/src/microlink.c", "x25519_base(keys[i].pub, keys[i].pri, 1)",
     "public keys are derived from the private ones at start, and a key that could not be saved is reported"),
    ("microlink/components/microlink/src/nacl_box.c", "CONFIG_ML_MAX_PEERS + 8",
     "the shared-key cache has room for every peer"),
    ("microlink/components/microlink/src/nacl_box.c", "ml_psram_calloc(NACL_SHARED_CACHE_SIZE",
     "the shared-key cache is in PSRAM"),
    ("components/tailscale/tailscale.cpp", "static const char *auth_key_kind(",
     "logs never show a part of the key the user pasted"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "tc_alone_ok ? pdMS_TO_TICKS(ML_TC_TAILNET_WAIT_MS)",
     "Tailcat works while the tailnet is not available"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "ml_psram_calloc(PENDING_PROBE_SLOTS",
     "the path probe table is in PSRAM"),
    ("firmware/caravan-tailscale.yaml", "netcheck_override: true",
     "home relay picked by measured latency (upstream netcheck_override)"),
    ("microlink/components/microlink/src/ml_derp.c", "ML_RELAY_PROBE_WAIT_MS",
     "a relay link that has gone quiet is pinged, and replaced if the ping gets no answer"),
    ("microlink/components/microlink/src/ml_derp.c", "ML_RELAY_WRITE_WAIT_MS",
     "a relay write may wait 5 s for the link instead of 500 ms before the link is dropped"),
    ("microlink/components/microlink/src/ml_tailcat.c", "tc_redial_tick",
     "a Tailcat relay connection still down after its three tries is dialled again, 5 s backing off to 60 s"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "ml_tailcat_accept_endpoints(ml, peer_idx",
     "a phone's old addresses are dropped when it sends its new list, so it can still connect directly"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "const int ep_read =",
     "all of a phone's address list is read, so its local addresses after the eighth entry are used"),
    ("microlink/components/microlink/src/ml_derp.c", 'ML_DIAG("%s relay: connected to %s',
     "remote access diagnostics (VPN Detailed Log): relay lines"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c", "ML_DIAG(\"WireGuard: handshake from",
     "remote access diagnostics (VPN Detailed Log): handshake results"),
    ("components/tailscale/tailscale.cpp", "ml_diag_set_enabled(enabled);",
     "remote access diagnostics follow the VPN Detailed Log switch"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c", "peer->last_session_millis",
     "a peer's old session is wiped after nine minutes"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c",
     "crypto_zero(private_key, sizeof(private_key));", "the copy of the private key made at start is wiped"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c", "The endpoint stays: ml_wg_mgr owns it.",
     "wiping an old session leaves a peer on the relay, not on a dead direct path"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "tailcat_reset_path(ml, idx);",
     "a phone app that was closed and opened again is answered over the relay, not its old path"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "the address goes with or without a session.",
     "a peer back on the relay is not answered at its old direct address"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "wireguardif_expire_endpoint((struct netif *)ml->wg_netif",
     "an address learned only from packets is dropped when they stop"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c",
     "peer->last_direct_rx = wireguard_sys_now();", "an address learned from packets is kept while they come"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c",
     "if (has_keys || device->had_session) {",
     "what is resent to a gone tailnet peer does not leave over Wi-Fi unencrypted"),
    ("microlink/components/microlink/components/wireguard_lwip/src/wireguardif.c", "->had_session = true;",
     "the first session keeps the tunnel's link up from then on"),
    ("components/tailscale/tailscale.cpp", "config.wg_port = this->local_port_();",
     "each unit has a UDP port of its own"),
    ("microlink/components/microlink/src/ml_wg_mgr.c", "local_port = wg_src_port(ml);",
     "WireGuard sends from the port its replies come back to"),
    ("microlink/components/microlink/src/ml_coord.c", "send_nat_check_probe(ml);",
     "the NAT type check compares two different servers"),
    ("microlink/components/microlink/src/ml_coord.c", "this reply: a new probe replaces the transaction ID.",
     "the NAT type check does not void the main STUN reply"),
    ("components/tailscale/tailscale.cpp", "2 * CONFIG_ML_STOP_TIMEOUT_MS",
     "a VPN restart waits until the old instance has stopped"),
]


def run(*cmd, cwd=None, check=True):
    return subprocess.run(cmd, cwd=cwd, check=check, text=True, capture_output=True)


def vendored():
    sha = open(VERSION_FILE).read().strip()
    if not re.fullmatch(r"[0-9a-f]{40}", sha):
        raise SystemExit("UPSTREAM_VERSION does not hold a full commit")
    return sha


def gh_json(url):
    req = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json"})
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)


def cmd_latest(args):
    head = gh_json(f"https://api.github.com/repos/{UPSTREAM}/commits/{BRANCH}")
    sha = head["sha"]
    when = datetime.datetime.fromisoformat(head["commit"]["committer"]["date"].replace("Z", "+00:00"))
    age = datetime.datetime.now(datetime.timezone.utc) - when
    if sha == vendored() or age.days < args.min_age_days:
        return
    # Only when the branch has something the vendored copy lacks (not when it is behind it).
    cmp = gh_json(f"https://api.github.com/repos/{UPSTREAM}/compare/{vendored()}...{sha}")
    # "diverged" means the vendored commit is off the branch (an unmerged pull request): applying
    # would revert that work, so it is not reported. Changes outside the vendored paths are not either.
    if cmp["status"] == "diverged":
        # Shows in the deps job's log: until fixed, no update is ever reported.
        print(f"{BRANCH} does not contain the vendored commit {vendored()} (merged with squash or "
              "rebase?). Check that the vendored paths match a commit on the branch and put that "
              "commit in UPSTREAM_VERSION", file=sys.stderr)
        return 1
    if cmp["status"] == "ahead" and any(
            f["filename"].startswith(tuple(p + "/" for p in PATHS)) for f in cmp.get("files", [])):
        print(sha)


def clone(tmp):
    d = os.path.join(tmp, "upstream")
    run("git", "clone", "--quiet", f"https://github.com/{UPSTREAM}.git", d)
    # The vendored commit may be on a branch that is gone (merged and deleted): fetch it by id.
    run("git", "fetch", "--quiet", "origin", vendored(), cwd=d, check=False)
    return d


def show(repo, rev, path):
    return subprocess.run(["git", "show", f"{rev}:{path}"], cwd=repo, check=True,
                          capture_output=True).stdout


# Phone-home code this project removed. An update must not bring it back under another name.
FORBIDDEN_TEXT = ["workers.dev", "X-Tlm-Key", "TAILSCALE_TELEMETRY_URL"]


def forbidden():
    found = []
    for top in PATHS:
        for d, _, names in os.walk(os.path.join(ROOT, top)):
            for n in names:
                p = os.path.join(d, n)
                rel = os.path.relpath(p, ROOT)
                if "telemetry" in n.lower():
                    found.append(f"{rel} (telemetry file)")
                    continue
                try:
                    text = open(p, encoding="utf-8", errors="ignore").read()
                except OSError:
                    continue
                found += [f"{rel} ({t})" for t in FORBIDDEN_TEXT if t in text]
    return found


def cmd_check(_args=None):
    bad = 0
    for f in forbidden():
        print(f"REMOVED CODE IS BACK: {f}")
        bad += 1
    for path, needle, what in PATCHES:
        p = os.path.join(ROOT, path)
        if not os.path.exists(p) or needle not in open(p).read():
            print(f"MISSING: {what} ({path})")
            bad += 1
    if bad:
        print(f"{bad} problem(s): a patch of this project is missing or removed code is back")
        return 1
    print(f"All {len(PATCHES)} patches present")
    return 0


def cmd_apply(args):
    old, new = vendored(), args.commit
    if not re.fullmatch(r"[0-9a-f]{40}", new):
        print("give the full 40-character commit that was reviewed")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        up = clone(tmp)
        # Only a commit on the branch: a commit from an unmerged pull request is refused.
        if run("git", "merge-base", "--is-ancestor", new, f"origin/{BRANCH}", cwd=up, check=False).returncode:
            print(f"{new} is not on {UPSTREAM} {BRANCH}: refusing")
            return 1
        # The new commit has to contain the vendored one, or the diff would revert its changes.
        if run("git", "merge-base", "--is-ancestor", old, new, cwd=up, check=False).returncode:
            print(f"{new} does not contain the vendored commit {old} (or it could not be fetched): "
                  f"refusing. Merge that work into {BRANCH} first, or vendor afresh by hand")
            return 1
        # Only files vendored here, plus files upstream added in this range.
        status = run("git", "diff", "--name-status", old, new, "--", *PATHS, cwd=up).stdout.split("\n")
        files, conflicts = [], []
        for line in filter(None, status):
            parts = line.split("\t")
            st, path = parts[0], parts[-1]
            local = os.path.join(ROOT, path)
            if st.startswith("R"):  # renamed upstream: not handled automatically
                conflicts.append(f"{parts[1]} -> {path} (renamed upstream)")
                continue
            if st.startswith("A"):
                if os.path.exists(local):
                    conflicts.append(f"{path} (added upstream, already exists here)")
                    continue
                os.makedirs(os.path.dirname(local), exist_ok=True)
                open(local, "wb").write(show(up, new, path))
                files.append(path)
                continue
            if not os.path.exists(local):  # a file not vendored here
                continue
            if st.startswith("D"):
                if open(local, "rb").read() == show(up, old, path):
                    os.remove(local)
                    files.append(path)
                else:
                    conflicts.append(f"{path} (deleted upstream, changed here)")
                continue
            # Three-way merge: this tree's copy against upstream's old and new release.
            base = os.path.join(tmp, "base")
            theirs = os.path.join(tmp, "theirs")
            open(base, "wb").write(show(up, old, path))
            open(theirs, "wb").write(show(up, new, path))
            r = run("git", "merge-file", "-L", "this project", "-L", old, "-L", new,
                    local, base, theirs, check=False)
            files.append(path)
            if r.returncode != 0:
                conflicts.append(f"{path} (conflict markers left in the file)")
        date = run("git", "log", "-1", "--format=%ad", "--date=short", new, cwd=up).stdout.strip()
    open(VERSION_FILE, "w").write(new + "\n")
    md = open(UPSTREAM_MD).read()
    md = re.sub(r"at commit\n`[0-9a-f]{40}` \([\d-]+\)", f"at commit\n`{new}` ({date})", md)
    open(UPSTREAM_MD, "w").write(md)
    print(f"{old[:12]} -> {new[:12]}: {len(files)} files")
    if conflicts:
        print("Upstream changes did not apply cleanly, resolve these by hand:")
        print("\n".join("  " + c for c in conflicts))
        return 1
    return cmd_check()


def cmd_notes(args):
    with tempfile.TemporaryDirectory() as tmp:
        up = clone(tmp)
        log = run("git", "log", "--no-merges", "--format=- %h %s", f"{args.old}..{args.new}",
                  "--", *PATHS, cwd=up).stdout
    print(log.strip())


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("latest")
    p.add_argument("--min-age-days", type=int, default=0)
    p = sub.add_parser("apply")
    p.add_argument("commit")
    sub.add_parser("check")
    p = sub.add_parser("notes")
    p.add_argument("old")
    p.add_argument("new")
    a = ap.parse_args()
    sys.exit({"latest": cmd_latest, "apply": cmd_apply, "check": cmd_check, "notes": cmd_notes}[a.cmd](a) or 0)


if __name__ == "__main__":
    main()
