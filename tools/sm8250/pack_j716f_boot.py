#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Pack a J716F boot image while preserving the stock boot shell.

The Lenovo TB-J716F bootloader expects a raw arm64 Image in an Android boot v2
image and does not decompress the kernel. The stock boot shell carries the
dtb, the first-stage ramdisk and the board-specific command line used by the
device. For the 6.18 kernel we replace the kernel (and optionally the DTB with
the compiled J716F DTB), keep the other stock segments and recompute the boot
header SHA-1 id.

The known-good J716F images on this device are zero padded to the 96 MiB boot
partition and do not carry the stock AVB footer. This packer deliberately uses
that proven layout and does not invent AVB metadata.
"""

import argparse
import hashlib
import struct
from pathlib import Path

BOOT_MAGIC = b"ANDROID!"
PAGE_SIZE = 4096
BOOT_PARTITION_SIZE = 96 * 1024 * 1024
HEADER_PAGE_SIZE = PAGE_SIZE
HEADER_V2_SIZE = 0x67C
CMDLINE_OFFSET = 64
CMDLINE_SIZE = 512

# (segment name, header size field offset)
SIZE_FIELDS = (
    ("kernel", 8),
    ("ramdisk", 16),
    ("second", 24),
    ("recovery_dtbo", 1632),
    ("dtb", 1648),
)


def align(value, page=PAGE_SIZE):
    return (value + page - 1) // page * page


def read_header_page(path):
    with path.open("rb") as f:
        header = f.read(HEADER_PAGE_SIZE)
    if len(header) != HEADER_PAGE_SIZE or header[:8] != BOOT_MAGIC:
        raise ValueError(f"{path}: not an Android boot image")
    page_size = struct.unpack_from("<I", header, 36)[0]
    header_version = struct.unpack_from("<I", header, 40)[0]
    header_size = struct.unpack_from("<I", header, 1644)[0]
    if page_size != PAGE_SIZE or header_version != 2:
        raise ValueError(f"{path}: expected boot header v2 / page 4096")
    if header_size != HEADER_V2_SIZE:
        raise ValueError(f"{path}: unexpected boot header size 0x{header_size:x}")
    return header


def read_stock_boot(path):
    header = read_header_page(path)
    raw = path.read_bytes()
    if len(raw) != BOOT_PARTITION_SIZE:
        raise ValueError(
            f"{path}: expected {BOOT_PARTITION_SIZE} byte boot partition, got {len(raw)}"
        )
    segments = {}
    offset = HEADER_PAGE_SIZE
    for name, field in SIZE_FIELDS:
        size = struct.unpack_from("<I", header, field)[0]
        segments[name] = raw[offset:offset + size]
        if len(segments[name]) != size:
            raise ValueError(f"{path}: truncated {name} segment")
        offset += align(size)
    return header, segments


def read_shell_dir(path):
    header = read_header_page(path / "header.bin")
    segments = {
        "ramdisk": (path / "ramdisk.bin").read_bytes(),
        "dtb": (path / "dtb.bin").read_bytes(),
        "second": b"",
        "recovery_dtbo": b"",
        "kernel": b"",
    }
    return header, segments


def prepend_cmdline(header, prefix):
    """Prepend extra kernel arguments to the boot v2 main command line."""
    if not prefix:
        return header
    if "\0" in prefix:
        raise ValueError("cmdline prefix must not contain NUL")
    prefix = prefix.strip()
    if not prefix:
        return header
    current = bytes(header[CMDLINE_OFFSET:CMDLINE_OFFSET + CMDLINE_SIZE]).split(b"\0", 1)[0]
    command_line = prefix.encode("utf-8") + b" " + current
    if len(command_line) >= CMDLINE_SIZE:
        raise ValueError(
            f"prepended cmdline is too long ({len(command_line)} bytes, max {CMDLINE_SIZE - 1})"
        )
    result = bytearray(header)
    result[CMDLINE_OFFSET:CMDLINE_OFFSET + CMDLINE_SIZE] = command_line.ljust(
        CMDLINE_SIZE, b"\0"
    )
    return result


def drop_cmdline_prefixes(header, prefixes):
    """Drop tokens from the boot v2 main command line by prefix."""
    encoded = []
    for prefix in prefixes:
        prefix = prefix.strip()
        if not prefix:
            raise ValueError("cmdline drop prefix must not be empty")
        if "\0" in prefix:
            raise ValueError("cmdline drop prefix must not contain NUL")
        encoded.append(prefix.encode("utf-8"))
    if not encoded:
        return header, []

    current = bytes(header[CMDLINE_OFFSET:CMDLINE_OFFSET + CMDLINE_SIZE]).split(b"\0", 1)[0]
    kept = []
    removed = []
    for token in current.split():
        if any(token.startswith(prefix) for prefix in encoded):
            removed.append(token.decode("utf-8", "replace"))
        else:
            kept.append(token)
    if not removed:
        return header, []

    command_line = b" ".join(kept)
    if len(command_line) >= CMDLINE_SIZE:
        raise ValueError(
            f"filtered cmdline is too long ({len(command_line)} bytes, max {CMDLINE_SIZE - 1})"
        )
    result = bytearray(header)
    result[CMDLINE_OFFSET:CMDLINE_OFFSET + CMDLINE_SIZE] = command_line.ljust(
        CMDLINE_SIZE, b"\0"
    )
    return result, removed


def validate_shell(header, segments, source):
    page_size = struct.unpack_from("<I", header, 36)[0]
    if page_size != PAGE_SIZE:
        raise ValueError(f"{source}: unexpected page size {page_size}")
    if segments["ramdisk"][:2] != b"\x1f\x8b":
        raise ValueError(f"{source}: ramdisk is not gzip")
    if segments["dtb"][:4] != b"\xd0\x0d\xfe\xed":
        raise ValueError(f"{source}: dtb is not an FDT")
    if segments["second"] or segments["recovery_dtbo"]:
        raise ValueError(f"{source}: stock second/recovery_dtbo segments are not supported")


def compute_boot_id(segments):
    sha1 = hashlib.sha1()
    for name, _field in SIZE_FIELDS:
        segment = segments[name]
        sha1.update(segment)
        sha1.update(struct.pack("<I", len(segment)))
    return sha1.digest()


def pack(header, segments, kernel, image_size):
    if kernel[:2] == b"\x1f\x8b":
        raise ValueError("kernel is gzip-compressed; TB-J716F ABL needs the raw Image")
    if len(kernel) < 64 or kernel[56:60] != b"ARM\x64":
        raise ValueError("kernel is not an arm64 Linux Image")

    segments = dict(segments)
    segments["kernel"] = kernel
    header = bytearray(header)
    for name, field in SIZE_FIELDS:
        struct.pack_into("<I", header, field, len(segments[name]))
    boot_id = compute_boot_id(segments)
    header[576:608] = boot_id.ljust(32, b"\0")

    out = bytearray(header)
    for name, _field in SIZE_FIELDS:
        out.extend(segments[name])
        out.extend(b"\0" * (align(len(out)) - len(out)))

    if len(out) > image_size:
        raise ValueError(
            f"boot content is {len(out)} bytes, larger than target {image_size} bytes"
        )
    out.extend(b"\0" * (image_size - len(out)))
    return bytes(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--stock-boot", type=Path, help="full stock J716F boot image")
    source.add_argument("--shell-dir", type=Path, help="directory with header.bin, ramdisk.bin, dtb.bin")
    parser.add_argument("--kernel-image", required=True, type=Path)
    parser.add_argument(
        "--dtb-file",
        type=Path,
        help="replace the stock boot DTB with this compiled J716F DTB",
    )
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--image-size", type=int, default=BOOT_PARTITION_SIZE)
    parser.add_argument(
        "--prepend-cmdline",
        default="",
        help="extra kernel arguments placed before the stock command line",
    )
    parser.add_argument(
        "--drop-cmdline-prefix",
        action="append",
        default=[],
        help="drop command line tokens starting with this prefix (repeatable, applied before prepend)",
    )
    args = parser.parse_args()

    if args.stock_boot:
        header, segments = read_stock_boot(args.stock_boot)
        source_name = str(args.stock_boot)
    else:
        header, segments = read_shell_dir(args.shell_dir)
        source_name = str(args.shell_dir / "header.bin")
    validate_shell(header, segments, source_name)
    if args.dtb_file:
        dtb = args.dtb_file.read_bytes()
        if dtb[:4] != b"\xd0\x0d\xfe\xed":
            raise ValueError(f"{args.dtb_file}: dtb is not an FDT")
        segments["dtb"] = dtb
    header, dropped_cmdline = drop_cmdline_prefixes(header, args.drop_cmdline_prefix)
    header = prepend_cmdline(header, args.prepend_cmdline)
    kernel = args.kernel_image.read_bytes()
    image = pack(header, segments, kernel, args.image_size)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(image)
    print(
        f"J716F boot image: {args.out} ({len(image)} B, "
        f"sha256={hashlib.sha256(image).hexdigest()})"
    )
    print(
        f"kernel={len(kernel)} ramdisk={len(segments['ramdisk'])} "
        f"dtb={len(segments['dtb'])} cmdline preserved"
    )
    if args.prepend_cmdline:
        print(f"prepended cmdline: {args.prepend_cmdline.strip()}")
    if dropped_cmdline:
        print(f"dropped cmdline: {' '.join(dropped_cmdline)}")


if __name__ == "__main__":
    main()
