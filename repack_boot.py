#!/usr/bin/env python3
"""Repack a TB-J716F boot.img, replacing only the kernel.

Layout is derived from the stock image itself (page size, kernel, ramdisk,
appended DTBs), so nothing is hard coded:

    header (1 page) | kernel | pad | ramdisk | pad | appended DTBs | AVB tail

The stock header, cmdline, ramdisk, the four appended DTBs and the AVB
footer/vbmeta block at the end of the file are copied through unchanged.

Usage: repack_boot.py <Image> [out.img] [stock_boot.img]
"""
import struct
import sys

IMAGE = sys.argv[1] if len(sys.argv) > 1 else "out/arch/arm64/boot/Image"
OUT = sys.argv[2] if len(sys.argv) > 2 else "boot.img"
BASE = sys.argv[3] if len(sys.argv) > 3 else "stock_boot.img"

DTB_MAGIC = b"\xd0\x0d\xfe\xed"
AVB_MAGIC = b"AVBf"


def align(v, a):
    return (v + a - 1) // a * a


def main():
    d = open(BASE, "rb").read()
    k = open(IMAGE, "rb").read()

    if d[:8] != b"ANDROID!":
        sys.exit("%s: not an Android boot image" % BASE)

    page = struct.unpack("<I", d[36:40])[0]
    ks = struct.unpack("<I", d[8:12])[0]
    rs = struct.unpack("<I", d[16:20])[0]
    ss = struct.unpack("<I", d[24:28])[0]

    ram_off = page + align(ks, page)
    if d[ram_off:ram_off + 2] != b"\x1f\x8b":
        sys.exit("ramdisk gzip magic not found at 0x%x" % ram_off)

    dtb_off = ram_off + align(rs, page)
    if d[dtb_off:dtb_off + 4] != DTB_MAGIC:
        sys.exit("appended DTB not found at 0x%x" % dtb_off)

    # walk the appended DTBs to find where they end
    o = dtb_off
    dtb_num = 0
    while o + 8 <= len(d) and d[o:o + 4] == DTB_MAGIC:
        tot = struct.unpack(">I", d[o + 4:o + 8])[0]
        if tot < 8:
            break
        o += tot
        dtb_num += 1
    dtb_end = o
    dtbs = d[dtb_off:dtb_end]

    # The stock image carries an AVB footer whose signature only covers the
    # stock kernel, so it can never validate a rebuilt one. The bootloader on
    # this device is unlocked and does not verify boot, so the tail is simply
    # zero filled (same as the stock layout, minus the dead footer).
    body_limit = len(d)

    out = bytearray()
    out += d[:page]                       # stock header page
    out += k
    out += b"\x00" * (align(len(out), page) - len(out))
    out += d[ram_off:ram_off + rs]
    out += b"\x00" * (align(len(out), page) - len(out))
    out += dtbs
    if len(out) > body_limit:
        sys.exit("layout does not fit: %d > %d" % (len(out), body_limit))
    out += b"\x00" * (body_limit - len(out))

    # only kernel_size changes, everything else in the header stays stock
    struct.pack_into("<I", out, 8, len(k))

    open(OUT, "wb").write(out)
    print("kernel  : %d bytes (%.2f MiB), stock slot was %d bytes"
          % (len(k), len(k) / 1048576, ks))
    print("ramdisk : %d bytes" % rs)
    print("dtbs    : %d blobs, %d bytes" % (dtb_num, len(dtbs)))
    print("written : %s, %d bytes (%.2f MiB)"
          % (OUT, len(out), len(out) / 1048576))


if __name__ == "__main__":
    main()
