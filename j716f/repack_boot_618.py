#!/usr/bin/env python3
"""Pack the 6.18 J716F kernel Image + mainline DTB into the stock boot shell.

The stock TB-J716F boot.img is an Android boot header v2 image:

    header page | kernel | pad | ramdisk | pad | second | pad | dtb | pad | AVB

Commands in the stock header are:

    kernel_size    offset 8     (u32)
    ramdisk_size   offset 16    (u32)
    second_size    offset 24    (u32)
    page_size      offset 36    (u32)
    header_version offset 40    (u32)
    cmdline        offset 64    (512 bytes)
    id             offset 576   (SHA1)
    recovery_dtbo  offset 1632  (size u32 / offset u64 / header_size u32)
    dtb_size       offset 1648  (u32)
    dtb_addr       offset 1652  (u64)

The stock image stores the generic kona DTBs in the DTB section and sets
dtb_size accordingly.  A mainline kernel must replace that section with its
own board DTB, so *both* dtb_size (offset 1648) and the boot-image SHA1 id
(offset 576) have to be updated.  Leaving dtb_size at the stock value of
1597734 while only 176193 bytes of DTB follow makes the Qualcomm ABL fail to
load the DTB and fall straight back to fastboot.

dtb_addr (0x1f00000) and all load addresses are kept from the stock image.
The stock Android ramdisk and cmdline are preserved.

A mainline DTB also requires a matching no-op DTBO on dtbo_a/dtbo_b; the stock
Android DTBO must not be applied on top of it.  See make_noop_dtbo.py.

Usage: repack_boot_618.py <Image> <DTB> <stock_boot> [out]
"""
import hashlib
import struct
import sys


def align(value, boundary):
    return (value + boundary - 1) // boundary * boundary


def pad(data, page):
    return data + b"\x00" * (align(len(data), page) - len(data))


def main():
    img_path = sys.argv[1] if len(sys.argv) > 1 else "Image"
    dtb_path = sys.argv[2] if len(sys.argv) > 2 else "sm8250-lenovo-j716f.dtb"
    base_path = sys.argv[3] if len(sys.argv) > 3 else "stock_boot.img"
    out_path = sys.argv[4] if len(sys.argv) > 4 else "boot-J716F-6.18.img"

    base = open(base_path, "rb").read()
    kernel = open(img_path, "rb").read()
    dtb = open(dtb_path, "rb").read()

    if base[:8] != b"ANDROID!":
        sys.exit("%s: not an Android boot image" % base_path)
    if kernel[56:60] != b"ARM\x64" and kernel[:4] != b"ARMd":
        sys.exit("%s: not an ARM64 Image" % img_path)
    if dtb[:4] != b"\xd0\x0d\xfe\xed":
        sys.exit("%s: not a DTB" % dtb_path)

    fields = struct.unpack_from("<10I", base, 8)
    (ks, ka, rs, ra, ss, sa, ta, page, hv, osv) = fields
    recovery_size, recovery_offset, header_size = struct.unpack_from("<IQI", base, 1632)
    dtb_size, dtb_addr = struct.unpack_from("<IQ", base, 1648)

    if hv != 2 or page != 4096:
        sys.exit("expected boot header v2/page 4096, got v%d/page %d" % (hv, page))
    if recovery_size or ss:
        sys.exit("template has recovery_dtbo/second sections; unsupported layout")
    if header_size != 1660 or not dtb_addr:
        sys.exit("unexpected header_size (%d) or dtb_addr (%#x)" % (header_size, dtb_addr))

    k_off = page
    r_off = k_off + align(ks, page)
    s_off = r_off + align(rs, page)
    ramdisk = base[r_off:r_off + rs]
    if len(ramdisk) != rs or ramdisk[:2] != b"\x1f\x8b":
        sys.exit("stock ramdisk not found at %#x" % r_off)

    # Rebuild the DTB-section offset from the *new* layout; do not use the old
    # stock dtb offset, the kernel/ramdisk sizes are different.
    new_dtb_off = page + align(len(kernel), page) + align(len(ramdisk), page)

    header = bytearray(base[:page])
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 16, len(ramdisk))
    struct.pack_into("<I", header, 24, 0)
    struct.pack_into("<I", header, 36, page)
    struct.pack_into("<I", header, 1648, len(dtb))
    struct.pack_into("<Q", header, 1652, dtb_addr)

    # boot_img_hdr id: SHA1(kernel|size, ramdisk|size, second|size,
    # recovery_dtbo|size, dtb|size), sizes little-endian u32.
    digest = hashlib.sha1()
    for part in (kernel, ramdisk, b"", b"", dtb):
        digest.update(part)
        digest.update(struct.pack("<I", len(part)))
    header[576:596] = digest.digest()

    out = bytearray(header)
    out += pad(kernel, page)
    out += pad(ramdisk, page)
    out += pad(dtb, page)
    if len(out) > len(base):
        sys.exit("new image %d exceeds partition template %d" % (len(out), len(base)))
    out += b"\x00" * (len(base) - len(out))
    open(out_path, "wb").write(out)

    # Re-parse the written image and verify all header fields and payloads.
    chk = open(out_path, "rb").read()
    cks, cka, crs, cra, css, csa, cta, cpage, chv, cosv = struct.unpack_from("<10I", chk, 8)
    cdtbsz, cdtbaddr = struct.unpack_from("<IQ", chk, 1648)
    ck_off = cpage
    cr_off = ck_off + align(cks, cpage)
    cd_off = cr_off + align(crs, cpage)
    cdigest = hashlib.sha1()
    for part in (chk[ck_off:ck_off + cks], chk[cr_off:cr_off + crs], b"", b"",
                 chk[cd_off:cd_off + cdtbsz]):
        cdigest.update(part)
        cdigest.update(struct.pack("<I", len(part)))
    if (chk[:8] != b"ANDROID!" or chk[576:596] != cdigest.digest()
            or cks != len(kernel) or crs != len(ramdisk)
            or chk[cd_off:cd_off + cdtbsz] != dtb
            or cdtbsz != len(dtb) or cdtbaddr != dtb_addr
            or chk[ck_off:ck_off + cks] != kernel):
        sys.exit("verification of rebuilt boot image failed")

    print("header  : v%d page %d dtb_addr %#x" % (hv, page, dtb_addr))
    print("sizes   : kernel %d, ramdisk %d, second 0, dtb %d (stock dtb_size was %d)"
          % (len(kernel), len(ramdisk), len(dtb), dtb_size))
    print("layouts : ramdisk %#x, dtb %#x" % (cr_off, cd_off))
    print("sha1 id : %s" % digest.hexdigest())
    print("written : %s, %d bytes (%.2f MiB)"
          % (out_path, len(out), len(out) / 1048576))


if __name__ == "__main__":
    main()
