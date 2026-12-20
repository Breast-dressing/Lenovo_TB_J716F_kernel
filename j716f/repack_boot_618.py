#!/usr/bin/env python3
"""Pack a 6.18 J716F kernel Image + compiled DTB into the stock boot shell.

The stock TB-J716F boot.img is an Android boot header v2 image:

    header page | kernel | pad | ramdisk | pad | second (none) | appended DTBs | AVB

The bootloader on this device is unlocked (vbmeta verification/verity disabled),
so the stale AVB footer is zero filled, exactly like the earlier 4.19 repacks.
The header page (except kernel_size), cmdline and the stock Android ramdisk are
preserved.  The four stock 4.19 DTBs are replaced by the DTB built from this
kernel tree.

Usage: repack_boot_618.py <Image> <DTB> <stock_boot> [out]
"""
import struct
import sys

DTB_MAGIC = b"\xd0\x0d\xfe\xed"


def align(v, a):
    return (v + a - 1) // a * a


def walk_dtbs(data, off):
    o = off
    n = 0
    while o + 8 <= len(data) and data[o:o + 4] == DTB_MAGIC:
        tot = struct.unpack(">I", data[o + 4:o + 8])[0]
        if tot < 8:
            break
        o += tot
        n += 1
    return o, n


def main():
    img_path = sys.argv[1] if len(sys.argv) > 1 else "Image"
    dtb_path = sys.argv[2] if len(sys.argv) > 2 else "sm8250-lenovo-j716f.dtb"
    base_path = sys.argv[3] if len(sys.argv) > 3 else "stock_boot.img"
    out_path = sys.argv[4] if len(sys.argv) > 4 else "boot-J716F-6.18.img"

    d = open(base_path, "rb").read()
    k = open(img_path, "rb").read()
    dtb = open(dtb_path, "rb").read()

    if d[:8] != b"ANDROID!":
        sys.exit("%s: not an Android boot image" % base_path)
    if k[:4] != b"ARMd" and k[56:60] != b"ARM\x64":
        sys.exit("%s: not an ARM64 Image" % img_path)
    if dtb[:4] != DTB_MAGIC:
        sys.exit("%s: not a DTB" % dtb_path)

    (ks, ka, rs, ra, ss, sa, ta, page, hv) = struct.unpack_from("<IIIIIIIII", d, 8)
    if hv != 2:
        sys.exit("expected boot header v2, got %d" % hv)

    ram_off = page + align(ks, page)
    if d[ram_off:ram_off + 2] != b"\x1f\x8b":
        sys.exit("ramdisk gzip magic not found at 0x%x" % ram_off)
    if ss:
        sys.exit("unexpected second stage (%d bytes)" % ss)

    dtb_off = ram_off + align(rs, page)
    dtb_end, dtb_num = walk_dtbs(d, dtb_off)
    if not dtb_num:
        sys.exit("no appended DTB found at 0x%x" % dtb_off)

    body_limit = len(d)
    out = bytearray()
    out += d[:page]
    out += k
    out += b"\x00" * (align(len(out), page) - len(out))
    out += d[ram_off:ram_off + rs]
    out += b"\x00" * (align(len(out), page) - len(out))
    out += dtb

    if len(out) > body_limit:
        sys.exit("layout does not fit: %d > %d" % (len(out), body_limit))
    out += b"\x00" * (body_limit - len(out))
    struct.pack_into("<I", out, 8, len(k))

    open(out_path, "wb").write(out)
    print("kernel  : %d bytes (%.2f MiB), stock was %d bytes"
          % (len(k), len(k) / 1048576, ks))
    print("ramdisk : %d bytes (unchanged stock Android ramdisk)" % rs)
    print("dtbs    : %d stock blobs (%d bytes) replaced by 1 new DTB (%d bytes)"
          % (dtb_num, dtb_end - dtb_off, len(dtb)))
    print("written : %s, %d bytes (%.2f MiB)"
          % (out_path, len(out), len(out) / 1048576))


if __name__ == "__main__":
    main()
