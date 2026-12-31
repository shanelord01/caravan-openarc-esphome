#!/usr/bin/env python3
"""Signs a release's update files, so units on 1.10 or later will install them.

  <command that prints the private key> | python3 tools/sign_release.py <site folder>
  python3 tools/sign_release.py <site folder> --check     only checks a signed release, needs no key

Give it the folder the release build makes: a manifest for each board (atoms3r.json and so on) and
the images they name. Each manifest's update image (*.ota.bin) is signed in place and the md5 in
the manifest is brought up to date. The factory image, for USB, needs no signature.

The key (RSA 3072, PEM) is read from standard input, and is never written to disk or printed. It
must be one of the keys in firmware/caravan-signing.yaml, or units would refuse the result. Every
image is checked after signing, and nothing is changed unless all of them pass.

The board and version inside each image must be the ones its manifest gives, and the image for the web
installer must hold the same firmware. Images already signed are signed again from scratch.

Signing needs esptool 5 or later (it comes with ESPHome). Checking needs only Python.
"""
import argparse
import hashlib
import io
import json
import os
import pathlib
import re
import struct
import sys
import tempfile
import zlib

BLOCK = 1216
SECTOR = 4096
APP_OFFSET = 0x10000  # where the app goes in a unit's flash
KEYS = pathlib.Path(__file__).resolve().parent.parent / "firmware" / "caravan-signing.yaml"


def stop(msg):
    sys.exit(f"sign_release: {msg}")


def trusted_digests(path):
    found = re.findall(r"^\s*(?:spare_)?signing_key:\s*\"?([0-9a-fA-F]{64})\"?\s*$", path.read_text(), re.M)
    if not found:
        stop(f"no key digests in {path}")
    return {d.lower() for d in found}


def image_length(d):
    """The length of the app image itself, as the unit works it out."""
    if len(d) < 24 or d[0] != 0xE9:
        stop("not an ESP32 app image")
    pos = 24
    for _ in range(d[1]):
        if pos + 8 > len(d):
            stop("the image is cut short")
        pos += 8 + struct.unpack_from("<I", d, pos + 4)[0]
    pos = (pos + 16) & ~15  # checksum byte, padded to 16
    if d[23]:
        pos += 32  # SHA-256 of the image
    if pos > len(d):
        stop("the image is cut short")
    return pos


def check_image(d):
    """The image's own checksum and hash, which the unit checks before anything else."""
    n = image_length(d)
    pos, xor = 24, 0xEF
    for _ in range(d[1]):
        size = struct.unpack_from("<I", d, pos + 4)[0]
        for byte in set(part := d[pos + 8:pos + 8 + size]):
            xor ^= byte if part.count(byte) & 1 else 0
        pos += 8 + size
    end = n - 32 if d[23] else n
    if d[end - 1] != xor or (d[23] and hashlib.sha256(d[:end]).digest() != d[end:n]):
        stop("the image is damaged")


def key_digest(block):
    return hashlib.sha256(block[36:812]).hexdigest()


def sign(data, pem, partition):
    import espsecure

    end = -(-image_length(data) // SECTOR) * SECTOR
    # Only 0xFF padding or an earlier signature may follow the image. Anything else would be signed too.
    tail = data[image_length(data):end]
    if tail.strip(b"\xff") and tail.strip(b"\0"):
        stop("unexpected data after the image")
    body = data[:end].ljust(end, b"\xff")
    if len(body) + SECTOR > partition:
        stop(f"the signed image does not fit the unit's {partition // 1024} KB")
    with tempfile.TemporaryDirectory() as tmp:
        src, out = pathlib.Path(tmp, "in.bin"), pathlib.Path(tmp, "out.bin")
        src.write_bytes(body)
        key = io.BytesIO(pem)
        key.name = "key"
        with open(src, "rb") as f:
            espsecure.sign_data("2", [key], str(out), False, False, None, [], [], f)
        return out.read_bytes()


def pss_ok(sig, digest, n, e):
    """RSA-PSS with SHA-256 and a 32-byte salt, for a 3072-bit key (RFC 8017, 9.1.2)."""
    value = int.from_bytes(sig, "big")
    if n.bit_length() != 3072 or value >= n:
        return False
    em = pow(value, e, n).to_bytes(384, "big")
    masked, h = em[:351], em[351:383]
    if em[383] != 0xBC or masked[0] & 0x80:
        return False
    mask = b"".join(hashlib.sha256(h + struct.pack(">I", i)).digest() for i in range(11))[:351]
    db = bytes(a ^ b for a, b in zip(masked, mask))
    db = bytes([db[0] & 0x7F]) + db[1:]
    if db[:318] != bytes(318) or db[318] != 1:
        return False
    return hashlib.sha256(bytes(8) + digest + db[319:]).digest() == h


def check(signed, trusted, original=None):
    """Independent of espsecure: the same steps the unit takes."""
    n = image_length(signed)
    end = -(-n // SECTOR) * SECTOR
    if original is not None and signed[:n] != original[:image_length(original)]:
        stop("the signed image differs from the original")
    if len(signed) != end + SECTOR:
        stop("the image is not signed")
    b = signed[end:end + BLOCK]
    if b[0] != 0xE7 or b[1] != 2 or struct.unpack_from("<I", b, 1196)[0] != zlib.crc32(b[:1196]):
        stop("the signature block is damaged")
    if key_digest(b) not in trusted:
        stop(f"units don't trust this key ({key_digest(b)}): it is not in {KEYS.name}")
    digest = hashlib.sha256(signed[:end]).digest()
    modulus, exponent = int.from_bytes(b[36:420], "little"), struct.unpack_from("<I", b, 420)[0]
    if not pss_ok(b[812:1196][::-1], digest, modulus, exponent):
        stop("the signature does not match the image")


def check_tag(data, name, board, version):
    """The board and version inside the image (components/update_guard/image_tag.h). Units refuse an
    image whose tag isn't what its manifest says."""
    check_image(data)
    magic, tag_board, tag_version = struct.unpack_from("<4s24s16s", data, 288)
    if magic != b"OARC":
        stop(f"{name} doesn't say which board and version it is for: units would refuse it")
    tag_board, tag_version = (x.split(b"\0")[0].decode("ascii", "replace") for x in (tag_board, tag_version))
    if (tag_board, tag_version) != (board, version):
        stop(f"{name} is {tag_version} for {tag_board}, not {version} for {board}")


def check_usb_image(site, build, data, manifest_name):
    """The web installer's image must hold the same firmware as the update."""
    if not build.get("parts"):
        stop(f"{manifest_name} has no image for the web installer")
    for part in build["parts"]:
        path = site / part["path"]
        if path.resolve().parent != site.resolve() or not path.is_file():
            stop(f"{manifest_name} names {part['path']}, which isn't there")
        app = path.read_bytes()[APP_OFFSET - part["offset"]:]
        n = image_length(data)
        if app[:n] != data[:n]:
            stop(f"{path.name} doesn't hold the same firmware as the update")


def replace_all(files):
    """All of the files or none: written beside the old ones first, and put back if a rename fails."""
    old = {path: path.read_bytes() for path in files}
    new = {path: path.with_name(path.name + ".new") for path in files}
    done = []
    try:
        for path, tmp in new.items():
            tmp.write_bytes(files[path])
        for path, tmp in new.items():
            done.append(path)
            os.replace(tmp, path)
    except BaseException:
        for path in done:
            path.write_bytes(old[path])
        raise
    finally:
        for tmp in new.values():
            tmp.unlink(missing_ok=True)


def main():
    p = argparse.ArgumentParser(description="Sign a release's update files. The private key comes on standard input.")
    p.add_argument("site", type=pathlib.Path, help="folder with the manifests and images")
    p.add_argument("--keys", type=pathlib.Path, default=KEYS, help="file with the trusted key digests")
    p.add_argument("--partition", type=lambda s: int(s, 0), default=0x3C0000, help="size of the unit's app partition")
    p.add_argument("--check", action="store_true", help="check a signed release and change nothing")
    p.add_argument("--version", help="with --check: the version every manifest must offer")
    p.add_argument("--boards", help="the boards the release must have, with commas between")
    a = p.parse_args()
    trusted = trusted_digests(a.keys)
    if not a.check:
        if sys.stdin.isatty():
            stop("the private key goes to standard input, from the command that prints it")
        pem = sys.stdin.buffer.read()
        if b"PRIVATE KEY" not in pem:
            stop("no private key on standard input")

    files, signed, boards = {}, {}, set()
    for m in sorted(a.site.glob("*.json")):
        manifest = json.loads(m.read_text())
        for build in manifest.get("builds", []) if isinstance(manifest, dict) else []:
            ota = build.get("ota")
            if not ota:
                stop(f"{m.name} has no update")
            boards.add(m.stem)
            if a.version and manifest.get("version") != a.version:
                stop(f"{m.name} offers {manifest.get('version')}, not {a.version}")
            path = a.site / ota["path"]
            if path.resolve().parent != a.site.resolve():
                stop(f"{m.name} names a file outside the folder")
            data = path.read_bytes()
            if hashlib.md5(data).hexdigest() != ota["md5"]:
                stop(f"{path.name} is not the file {m.name} describes")
            check_tag(data, path.name, m.stem, manifest.get("version"))
            check_usb_image(a.site, build, data, m.name)
            if a.check:
                check(data, trusted)
                signed[path] = data
                continue
            if path not in signed:  # two manifests can name one image
                signed[path] = sign(data, pem, a.partition)
                check(signed[path], trusted, data)
            ota["md5"] = hashlib.md5(signed[path]).hexdigest()
            files[m] = json.dumps(manifest, indent=2).encode()
    if not signed:
        stop(f"no manifests with updates in {a.site}")
    if a.boards and boards != set(a.boards.split(",")):
        stop(f"the release is for {', '.join(sorted(boards))}, not {a.boards}")
    if not a.check:
        replace_all({**signed, **files})
    for path, data in signed.items():
        print(f"{'good' if a.check else 'signed'} {path.name}, key {key_digest(data[-SECTOR:])[:16]}")


if __name__ == "__main__":
    main()
