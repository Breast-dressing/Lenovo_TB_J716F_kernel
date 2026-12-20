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
    id             offset 576   (32 bytes: SHA1 + padding)
    extra_cmdline  offset 608   (1024 bytes)
    recovery_dtbo  offset 1632  (size u32 / offset u64 / header_size u32)
    dtb_size       offset 1648  (u32)
    dtb_addr       offset 1652  (u64)

The stock image stores the generic kona DTBs in the DTB section and sets
dtb_size accordingly.  A mainline kernel must replace that section with its
own board DTB, so *both* dtb_size (offset 1648) and the boot-image SHA1 id
(offset 576) have to be updated.  Leaving dtb_size at the stock value of
1597734 while only 176193 bytes of DTB follow makes the Qualcomm ABL fail to
load the DTB and fall straight back to fastboot.

The stock Android userspace also has to be adapted to the mainline kernel:

* The stock Android first stage gets ``androidboot.boot_devices=soc/...`` from
  ABL, while mainline exposes the same UFS controller at
  ``.../platform/soc@0/1d84000.ufshc``.  AOSP's ``GetBootDevices()`` uses the
  first matching ``androidboot.boot_devices=`` token from /proc/cmdline, so
  this script prepends our ``soc@0`` value to the boot header cmdline.  ABL
  appends its legacy value later; it is ignored by the first-stage init.
* The stock ramdisk /fstab.qcom also hardcodes ``/sys/devices/platform/soc``.
  The script changes those paths to ``soc@0`` while repacking the ramdisk.
  The kernel and its DTS are not changed to imitate the old vendor paths.

A mainline DTB also requires a matching no-op DTBO on dtbo_a/dtbo_b; the stock
Android DTBO must not be applied on top of it.  See make_noop_dtbo.py.

Usage: repack_boot_618.py <Image> <DTB> <stock_boot> [out]
"""
import gzip
import hashlib
import os
import struct
import subprocess
import sys
import tempfile


BOOT_CMDLINE_OFFSET = 64
BOOT_CMDLINE_SIZE = 512
BOOT_ID_OFFSET = 576
BOOT_EXTRA_CMDLINE_OFFSET = 608
BOOT_EXTRA_CMDLINE_SIZE = 1024

# This is the actual mainline sysfs platform-device path used by AOSP's
# GetBootDevices(); see Documentation/ABI/testing/sysfs-devices-platform-soc-ipa
# and the sm8250.dtsi "soc: soc@0" node.
MAINLINE_BOOT_DEVICES = "soc@0/1d84000.ufshc"

# The ramdisk's /fstab.qcom uses the old Android 4.19 kernel's path names.
FSTAB_REPLACEMENTS = (
    (b"/sys/devices/platform/soc/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/platform/soc.0/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/soc/", b"/sys/devices/platform/soc@0/"),
    (b"/sys/devices/soc.0/", b"/sys/devices/platform/soc@0/"),
    (b"/devices/platform/soc/", b"/devices/platform/soc@0/"),
    (b"/devices/soc/", b"/devices/platform/soc@0/"),
)


def align(value, boundary):
    return (value + boundary - 1) // boundary * boundary


def pad(data, page):
    return data + b"\x00" * (align(len(data), page) - len(data))


def apply_path_replacements(data, replacements):
    for old, new in replacements:
        data = data.replace(old, new)
    return data


def patch_ramdisk(ramdisk):
    """Return the stock ramdisk with its fstab adapted to mainline sysfs."""
    try:
        cpio_data = gzip.decompress(ramdisk)
    except Exception as exc:
        sys.exit("ramdisk is not a gzip cpio: %s" % exc)

    with tempfile.TemporaryDirectory(prefix="j716f-ramdisk-") as temporary:
        root = os.path.join(temporary, "root")
        os.mkdir(root)
        try:
            subprocess.run(
                ["cpio", "-idmu", "--quiet"],
                cwd=root,
                input=cpio_data,
                check=True,
            )
        except FileNotFoundError:
            sys.exit("cpio is required to patch the ramdisk")
        except subprocess.CalledProcessError as exc:
            sys.exit("failed to extract the stock ramdisk: %s" % exc)

        fstab_path = os.path.join(root, "fstab.qcom")
        if not os.path.isfile(fstab_path):
            sys.exit("stock ramdisk has no /fstab.qcom")
        old_fstab = open(fstab_path, "rb").read()
        new_fstab = apply_path_replacements(old_fstab, FSTAB_REPLACEMENTS)
        if old_fstab == new_fstab:
            sys.exit("ramdisk fstab.qcom has no legacy soc paths to adapt")
        if b"/sys/devices/platform/soc@0/1d84000.ufshc" not in new_fstab:
            sys.exit("patched ramdisk fstab lacks the mainline UFS sysfs_path")
        for legacy in (
            b"/sys/devices/platform/soc/",
            b"/sys/devices/platform/soc.0/",
            b"/sys/devices/soc/",
            b"/sys/devices/soc.0/",
            b"/devices/platform/soc/",
            b"/devices/soc/",
        ):
            if legacy in new_fstab:
                sys.exit("legacy path still present in ramdisk fstab: %r" % legacy)
        with open(fstab_path, "wb") as handle:
            handle.write(new_fstab)

        # Keep the original directory tree and file modes.  Repacking with
        # GNU cpio newc matches the format of the stock Android ramdisk.
        names = []
        for directory, dirnames, filenames in os.walk(root):
            dirnames.sort()
            filenames.sort()
            for name in dirnames + filenames:
                names.append(os.path.relpath(os.path.join(directory, name), root))
        names.sort()
        if not names:
            sys.exit("extracted ramdisk is empty")
        listing = b"".join(name.encode() + b"\0" for name in names)
        try:
            packed = subprocess.run(
                ["cpio", "-o", "-H", "newc", "--owner", "0:0", "--null", "--quiet"],
                cwd=root,
                input=listing,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=True,
            )
        except subprocess.CalledProcessError as exc:
            sys.exit("failed to repack the ramdisk: %s" % exc)
        new_ramdisk = gzip.compress(packed.stdout, compresslevel=9, mtime=0)

    # Verify the new ramdisk itself, not just the unpacked tree.
    check = gzip.decompress(new_ramdisk)
    if b"/sys/devices/platform/soc@0/1d84000.ufshc" not in check:
        sys.exit("verification of the patched ramdisk failed")
    if b"/sys/devices/platform/soc/1d84000.ufshc" in check:
        sys.exit("legacy sysfs_path survived in the patched ramdisk")
    return new_ramdisk


def adapt_cmdline(header):
    """Prepend the mainline boot_devices token without touching the id field."""
    main = header[BOOT_CMDLINE_OFFSET:BOOT_CMDLINE_OFFSET + BOOT_CMDLINE_SIZE]
    extra = header[BOOT_EXTRA_CMDLINE_OFFSET:BOOT_EXTRA_CMDLINE_OFFSET +
                   BOOT_EXTRA_CMDLINE_SIZE]
    main = main.split(b"\0", 1)[0].decode("ascii")
    extra = extra.split(b"\0", 1)[0].decode("ascii")
    token = "androidboot.boot_devices=" + MAINLINE_BOOT_DEVICES

    def strip_boot_devices(value):
        return " ".join(word for word in value.split()
                        if not word.startswith("androidboot.boot_devices="))

    main = strip_boot_devices(main)
    extra = strip_boot_devices(extra)

    # Prefer the first cmdline field so the token is seen before ABL's appended
    # legacy boot_devices arg.  The main field is 512 bytes including its NUL.
    new_main = token + (" " + main if main else "")
    if len(new_main.encode("ascii")) < BOOT_CMDLINE_SIZE:
        new_extra = extra
    else:
        new_main = main
        new_extra = token + (" " + extra if extra else "")
        if len(new_extra.encode("ascii")) >= BOOT_EXTRA_CMDLINE_SIZE:
            sys.exit("no room for the boot_devices override in the boot header")

    for offset, size, text in (
        (BOOT_CMDLINE_OFFSET, BOOT_CMDLINE_SIZE, new_main),
        (BOOT_EXTRA_CMDLINE_OFFSET, BOOT_EXTRA_CMDLINE_SIZE, new_extra),
    ):
        encoded = text.encode("ascii")
        if len(encoded) >= size:
            sys.exit("cmdline field at %#x would overflow" % offset)
        header[offset:offset + size] = encoded + b"\0" * (size - len(encoded))
    return token, new_main, new_extra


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
    (ks, ka, stock_rs, ra, ss, sa, ta, page, hv, osv) = fields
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
    stock_ramdisk = base[r_off:r_off + stock_rs]
    if len(stock_ramdisk) != stock_rs or stock_ramdisk[:2] != b"\x1f\x8b":
        sys.exit("stock ramdisk not found at %#x" % r_off)

    new_ramdisk = patch_ramdisk(stock_ramdisk)
    new_rs = len(new_ramdisk)

    # Rebuild the DTB-section offset from the *new* layout; do not use the old
    # stock dtb offset, the kernel/ramdisk sizes are different.
    new_dtb_off = page + align(len(kernel), page) + align(new_rs, page)

    header = bytearray(base[:page])
    token, new_main, new_extra = adapt_cmdline(header)
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 16, new_rs)
    struct.pack_into("<I", header, 24, 0)
    struct.pack_into("<I", header, 36, page)
    struct.pack_into("<I", header, 1648, len(dtb))
    struct.pack_into("<Q", header, 1652, dtb_addr)

    # boot_img_hdr id: SHA1(kernel|size, ramdisk|size, second|size,
    # recovery_dtbo|size, dtb|size), sizes little-endian u32.
    digest = hashlib.sha1()
    for part in (kernel, new_ramdisk, b"", b"", dtb):
        digest.update(part)
        digest.update(struct.pack("<I", len(part)))
    header[BOOT_ID_OFFSET:BOOT_ID_OFFSET + 20] = digest.digest()

    out = bytearray(header)
    out += pad(kernel, page)
    out += pad(new_ramdisk, page)
    out += pad(dtb, page)
    if len(out) > len(base):
        sys.exit("new image %d exceeds partition template %d" % (len(out), len(base)))
    out += b"\x00" * (len(base) - len(out))
    open(out_path, "wb").write(out)

    # Re-parse the written image and verify all header fields and payloads.
    chk = open(out_path, "rb").read()
    (cks, cka, crs, cra, css, csa, cta, cpage, chv, cosv) = struct.unpack_from("<10I", chk, 8)
    cdtbsz, cdtbaddr = struct.unpack_from("<IQ", chk, 1648)
    ck_off = cpage
    cr_off = ck_off + align(cks, cpage)
    cd_off = cr_off + align(crs, cpage)
    cdigest = hashlib.sha1()
    for part in (chk[ck_off:ck_off + cks], chk[cr_off:cr_off + crs], b"", b"",
                 chk[cd_off:cd_off + cdtbsz]):
        cdigest.update(part)
        cdigest.update(struct.pack("<I", len(part)))
    final_tokens = (new_main + " " + new_extra).split()
    first_token = next((word for word in final_tokens
                        if word.startswith("androidboot.boot_devices=")), None)
    if (chk[:8] != b"ANDROID!" or chk[BOOT_ID_OFFSET:BOOT_ID_OFFSET + 20] != cdigest.digest()
            or cks != len(kernel) or crs != new_rs
            or chk[cd_off:cd_off + cdtbsz] != dtb
            or cdtbsz != len(dtb) or cdtbaddr != dtb_addr
            or chk[ck_off:ck_off + cks] != kernel
            or chk[cr_off:cr_off + crs] != new_ramdisk
            or first_token != token):
        sys.exit("verification of rebuilt boot image failed")
    # ABL appends its own boot_devices arg after the header.  Verify that our
    # token is the first one in the header fields that AOSP reads.
    if b"androidboot.boot_devices=soc@" not in chk[64:64 + 512] + chk[608:608 + 1024]:
        sys.exit("mainline boot_devices override missing from header cmdline")

    print("header  : v%d page %d dtb_addr %#x" % (hv, page, dtb_addr))
    print("sizes   : kernel %d, ramdisk %d -> %d, second 0, dtb %d (stock dtb_size was %d)"
          % (len(kernel), stock_rs, new_rs, len(dtb), dtb_size))
    print("layouts : ramdisk %#x, dtb %#x" % (cr_off, cd_off))
    print("cmdline : %s (main %d bytes, extra %d bytes)" % (token, len(new_main), len(new_extra)))
    print("ramdisk : mainline soc@0 paths patched in fstab.qcom")
    print("sha1 id : %s" % digest.hexdigest())
    print("written : %s, %d bytes (%.2f MiB)"
          % (out_path, len(out), len(out) / 1048576))


if __name__ == "__main__":
    main()
