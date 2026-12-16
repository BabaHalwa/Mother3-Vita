#!/usr/bin/env python3
"""Read-only fingerprint and comparison of UPS patches against a common source."""

import argparse
import hashlib
import json
from pathlib import Path
import struct
import tomllib
import zipfile
import zlib

REVISION = {
    "size": 33554432,
    "sha1": "29a9a370e2996e5378ffd1220a783692bbd8a4b0",
    "sha256": "2a5f0177cf5a69848d13a3d0997208686c650ed77e81bf0733c77dc5b4249aef",
    "crc32": "e73b0f7d",
}
ROM_BASE = 0x08000000


def fingerprint(path):
    sha1 = hashlib.sha1()
    sha256 = hashlib.sha256()
    crc = size = 0
    with path.open("rb") as file:
        for block in iter(lambda: file.read(1024 * 1024), b""):
            size += len(block)
            sha1.update(block)
            sha256.update(block)
            crc = zlib.crc32(block, crc)
    return {"size": size, "sha1": sha1.hexdigest(), "sha256": sha256.hexdigest(),
            "crc32": f"{crc:08x}"}


def read_patch(path):
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            members = [name for name in archive.namelist() if name.lower().endswith(".ups")]
            if len(members) != 1:
                raise ValueError("the ZIP must contain exactly one UPS patch")
            return archive.read(members[0])
    return path.read_bytes()


def read_ups(path):
    patch = read_patch(path)
    if len(patch) < 18 or patch[:4] != b"UPS1":
        raise ValueError(f"{path} is not a UPS patch")
    source_crc, target_crc, patch_crc = struct.unpack("<III", patch[-12:])
    if zlib.crc32(patch[:-4]) != patch_crc:
        raise ValueError(f"{path} has an invalid patch CRC32")
    position = 4
    end = len(patch) - 12

    def number():
        nonlocal position
        value = 0
        shift = 1
        for _ in range(8):
            if position >= end:
                break
            byte = patch[position]
            position += 1
            value += (byte & 0x7f) * shift
            if byte & 0x80:
                return value
            shift <<= 7
            value += shift
        raise ValueError(f"{path} has an invalid UPS integer")

    source_size, target_size = number(), number()
    # These are XOR masks, never ROM bytes. With a common source and equal
    # output size, comparing masks gives exact target differences.
    if max(source_size, target_size) > 32 * 1024 * 1024:
        raise ValueError("UPS image exceeds the GBA cartridge size limit")
    mask = bytearray(max(source_size, target_size))
    offset = 0
    while position < end:
        offset += number()
        zero = patch.find(b"\0", position, end)
        if zero < 0 or offset + zero - position > len(mask):
            raise ValueError(f"{path} has a truncated or out-of-bounds XOR record")
        mask[offset:offset + zero - position] = patch[position:zero]
        offset += zero - position + 1
        position = zero + 1
    return source_crc, source_size, target_crc, target_size, mask, hashlib.sha256(patch).hexdigest()


def compare(old_path, new_path, config_path):
    old = read_ups(old_path)
    new = read_ups(new_path)
    if old[:2] != new[:2] or old[3] != new[3]:
        raise ValueError("comparison requires the same source CRC/size and equal output sizes")
    ranges = []
    start = None
    changed_bytes = 0
    for offset, (a, b) in enumerate(zip(old[4], new[4])):
        if a != b:
            changed_bytes += 1
            if start is None:
                start = offset
        elif start is not None:
            ranges.append((start, offset))
            start = None
    if start is not None:
        ranges.append((start, len(old[4])))
    result = {
        "source_crc32": f"{old[0]:08x}", "source_size": old[1], "target_size": old[3],
        "old_target_crc32": f"{old[2]:08x}", "new_target_crc32": f"{new[2]:08x}",
        "old_ups_sha256": old[5], "new_ups_sha256": new[5],
        "changed_bytes": changed_bytes, "changed_ranges": len(ranges),
        "rom_address_ranges_half_open": [[f"{ROM_BASE + lo:#010x}", f"{ROM_BASE + hi:#010x}"]
                                         for lo, hi in ranges],
    }
    if config_path:
        with config_path.open("rb") as file:
            config = tomllib.load(file)
        boundaries = config_path.parent / config["recompiler"]["boundaries"]
        overlaps = []
        for row in boundaries.read_text(encoding="utf-8").splitlines():
            parts = row.split()
            if not parts or parts[0].startswith("#"):
                continue
            try:
                address, limit = int(parts[0], 0), int(parts[1], 0)
            except (IndexError, ValueError):
                continue
            if address >= ROM_BASE and limit >= address and any(
                    address < ROM_BASE + end and ROM_BASE + start <= limit for start, end in ranges):
                overlaps.append(row)
        result["reviewed_boundary_overlaps"] = overlaps
        result["code_copy_overlaps"] = [
            copy["name"] for copy in config.get("code_copy", [])
            if any(copy["source_start"] < ROM_BASE + hi
                   and ROM_BASE + lo < copy["source_start"] + copy["size"] for lo, hi in ranges)
        ]
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    identify = commands.add_parser("identify")
    identify.add_argument("rom", type=Path)
    diff = commands.add_parser("compare")
    diff.add_argument("old_patch", type=Path)
    diff.add_argument("new_patch", type=Path)
    diff.add_argument("--config", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "identify":
            result = fingerprint(args.rom)
            match = result == REVISION
            print(json.dumps({**result, "revision": "English 1.3a" if match else None}, indent=2))
            return 0 if match else 1
        print(json.dumps(compare(args.old_patch, args.new_patch, args.config), indent=2))
        return 0
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        parser.exit(2, f"{error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
