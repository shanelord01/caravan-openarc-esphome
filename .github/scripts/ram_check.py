#!/usr/bin/env python3
"""Fails the build when a firmware image takes too much of the ESP32-S3's internal RAM.

The S3's internal RAM is one pool. What the image places there at link time (code that must run
from RAM, and static data) is gone before the first allocation, so it sets the free memory the
unit starts with. The VPN, Bluetooth, Wi-Fi and the page all allocate from what is left. This
check reads the image's sections and compares that total with a limit for each board.

It also checks the generated sdkconfig still has the settings that hand internal RAM back
(SDKCONFIG below), for boards with the VPN. Those change memory without changing the image.

Usage: ram_check.py <board> <firmware.elf> [sdkconfig]
Limits are in LIMITS below. Raise one only after checking the unit still runs well: free memory
after a day of use, the VPN connected, the page and the phone app working.
"""
import struct
import sys

# Internal RAM on the ESP32-S3, as the CPU sees it on its data and instruction buses.
RANGES = [(0x3FC88000, 0x3FD00000), (0x40370000, 0x403E0000)]

# Most internal RAM, in KB, the image may take on each board: what v1.09.02 takes (172.5,
# 175.3 and 162.2 KB) plus about 6 KB for ordinary growth.
LIMITS = {
    "atoms3-lite": 178,
    "atoms3r": 181,
    "freenove-s3": 168,
}


# Settings the VPN boards need for enough free memory (firmware/caravan-tailscale.yaml).
SDKCONFIG = {
    "CONFIG_ESP_WIFI_IRAM_OPT": None,          # None: must be off
    "CONFIG_ESP_WIFI_RX_IRAM_OPT": None,
    "CONFIG_ESP32S3_DATA_CACHE_16KB": "y",
    "CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP": "y",
    "CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM": "6",
}


def sdkconfig_problems(path):
    have = {}
    with open(path) as f:
        for line in f:
            if line.startswith("CONFIG_") and "=" in line:
                k, v = line.strip().split("=", 1)
                have[k] = v.strip('"')
    if "CONFIG_ML_NVS_MAX_PEERS" not in have:      # no VPN on this board
        return []
    bad = []
    for k, want in SDKCONFIG.items():
        if have.get(k) != want:
            bad.append(f"{k} is {have.get(k, 'not set')}, should be {want or 'not set'}")
    return bad


def internal_ram_bytes(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise SystemExit(f"{path}: not a 32-bit little-endian ELF")
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2E)

    def section(i):
        return struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize)

    strtab_off = section(shstrndx)[4]
    total, parts = 0, []
    for i in range(shnum):
        name_off, _type, flags, addr, _off, size = section(i)[:6]
        if not flags & 0x2 or size == 0:          # SHF_ALLOC: takes space on the chip
            continue
        name = data[strtab_off + name_off:data.index(b"\0", strtab_off + name_off)].decode()
        if name == ".dram0.dummy":                # the data-bus view of the code RAM: counted once
            continue
        if any(lo <= addr < hi for lo, hi in RANGES):
            parts.append((name, size))
            total += size
    return total, parts


def main():
    if len(sys.argv) not in (3, 4):
        raise SystemExit(__doc__)
    board, elf = sys.argv[1], sys.argv[2]
    failed = False
    if len(sys.argv) == 4:
        for problem in sdkconfig_problems(sys.argv[3]):
            print(f"::error::{board}: {problem}. The unit starts with less free memory.")
            failed = True
    total, parts = internal_ram_bytes(elf)
    kb = total / 1024
    for name, size in sorted(parts, key=lambda p: -p[1]):
        print(f"  {name:24} {size / 1024:7.1f} KB")
    if board not in LIMITS:
        print(f"::error::{board} has no internal RAM limit. Add it to LIMITS in {sys.argv[0]}.")
        sys.exit(1)
    limit = LIMITS[board]
    print(f"{board}: image takes {kb:.1f} KB of internal RAM (limit {limit} KB)")
    if kb > limit:
        print(f"::error::{board} takes {kb:.1f} KB of internal RAM, over its {limit} KB limit. "
              "Something now runs from or sits in internal RAM that didn't before; the unit starts "
              "with less free memory. Find it in the list above.")
        failed = True
    if failed:
        sys.exit(1)


if __name__ == "__main__":
    main()
